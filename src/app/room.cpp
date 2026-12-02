#include "room.h"
#include "lobby.h"
#include "util.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>

namespace fba {

namespace {
constexpr int M_CREATE = 2, M_JOIN = 3, M_ROOM = 5, M_ERROR = 6, M_GO = 7, M_PING = 15, M_REPORT = 16;
int64_t nowUs() {
    return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace

void RoomConn::start(const Params& p) {
    close();
    closing_ = false; handed_ = false;
    { std::lock_guard<std::mutex> lk(mu_); err_.clear(); room_ = RoomState{}; }
    state_ = CONNECTING;
    th_ = std::thread([this, p] { run(p); });
}

void RoomConn::close() {
    closing_ = true;
    if (!handed_.load()) {
        int fd = fd_.exchange(-1);
        if (fd >= 0) { shutdownSocket(fd); closeSocket(fd); }
    }
    if (th_.joinable()) th_.join();
    if (pinger_.joinable()) pinger_.join();
    state_ = OFF;
}

bool RoomConn::send(int type, const std::vector<uint8_t>& b) {
    std::lock_guard<std::mutex> lk(sendMu_);
    if (handed_.load()) return false;
    int fd = fd_.load();
    return fd >= 0 && sendFrame(fd, type, b);
}

int RoomConn::takeSocket(GoInfo& go) {
    if (state_ != GO) return -1;
    go = go_;
    return fd_.exchange(-1);
}

void RoomConn::run(Params p) {
    std::string err;
    int fd = tcpConnect(p.server, err);
    if (fd < 0) { std::lock_guard<std::mutex> lk(mu_); err_ = err; state_ = FAILED; return; }
    fd_ = fd;
    { Writer w; w.u8(Proto::AUTH_SESSION).str(p.session).u32(Proto::VERSION); send(Proto::AUTH, w.b); }
    { Writer w; w.u32(1); send(23, w.b); }   // CAPS: bit 0 = hiểu "@pmap" (đổi vị trí PL)
    if (p.code.empty()) {
        Writer w;
        w.str(p.game).str(p.fingerprint).str(p.title).str(p.password).u8(1 /* autostart */).u8(p.delay);
        w.blob(p.dat).u8(std::max(0, std::min(4, p.maxPlayers))).u8(p.record ? 1 : 0);
        send(M_CREATE, w.b);
    } else {
        Writer w; w.str(p.code).u8(p.spectator ? 1 : 0).str(p.fingerprint).str(p.password);
        send(M_JOIN, w.b);
    }
    state_ = WAITING;
    pinger_ = std::thread([this] {
        while (!closing_.load() && !handed_.load()) {
            Writer w; w.u32((uint32_t)nowUs());
            if (!send(M_PING, w.b)) return;
            for (int i = 0; i < 10 && !closing_.load() && !handed_.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    });
    std::deque<int> samples;
    std::vector<uint8_t> b;
    while (!closing_.load()) {
        if (!readFrame(fd, b, 1u << 20)) break;
        if (getenv("FBA_DEBUG")) fprintf(stderr, "[room] pkt %d len %zu\n", b[0], b.size());
        Reader r(b);
        switch (b[0]) {
            case M_ROOM: {
                RoomState s;
                s.code = r.str(); s.game = r.str(); s.title = r.str(); s.started = r.u8() != 0;
                int sl = r.u8(); s.mySlot = sl == 255 ? -1 : sl;
                for (auto& n : s.names) n = r.str();
                s.spectators = r.u16(); s.isHost = r.u8() != 0;
                for (int i = 0; i < 4; ++i) { if (r.more(2)) { int v = r.u16(); s.pings[i] = v == 0xffff ? -1 : v; } }
                std::lock_guard<std::mutex> lk(mu_);
                room_ = s;
                break;
            }
            case M_ERROR: {
                std::string m = r.str();
                std::lock_guard<std::mutex> lk(mu_);
                err_ = m; state_ = FAILED;
                closing_ = true;
                break;
            }
            case M_PING: {
                if (b.size() < 5) break;
                int rtt = (int)(((uint32_t)nowUs() - r.u32()) / 1000);
                if (rtt < 0 || rtt > 10000) break;
                samples.push_back(rtt);
                while (samples.size() > 8) samples.pop_front();
                std::vector<int> s(samples.begin(), samples.end());
                std::sort(s.begin(), s.end());
                int pm = s[std::max(0, (int)s.size() - 2)];
                ping_ = pm;
                Writer w; w.u8(pm & 0xff).u8((pm >> 8) & 0xff);
                send(M_REPORT, w.b);
                break;
            }
            case M_GO: {
                GoInfo g;
                int sl = r.u8(); g.slot = sl == 255 ? -1 : sl;
                g.active = r.u8(); g.delay = r.u8(); g.needState = r.u8() != 0;
                if (b.size() >= 11) { g.token = r.u32(); g.udpPort = r.u16(); }
                {
                    std::lock_guard<std::mutex> lk(sendMu_);   // chặn luồng ping trước khi giao socket
                    handed_ = true;
                }
                go_ = g;
                state_ = GO;
                if (pinger_.joinable()) pinger_.join();
                return;   // từ đây engine đọc / ghi socket
            }
            default: break;
        }
    }
    if (!handed_.load()) {
        int old = fd_.exchange(-1);
        if (old >= 0) closeSocket(old);
        std::lock_guard<std::mutex> lk(mu_);
        if (state_ != FAILED) { if (err_.empty() && !closing_.load()) err_ = "Mất kết nối phòng"; if (!err_.empty()) state_ = FAILED; }
    }
}

}  // namespace fba
