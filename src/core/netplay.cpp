#include "netplay.h"

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include "plat.h"

// Khung gói tin: [u32 độ dài (gồm 1 byte kiểu)] [u8 kiểu] [dữ liệu]; số nguyên little-endian.
static void put32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static uint32_t get32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

Netplay::Netplay(int fd, int slot, uint8_t active, int delay, bool needState, int udpPort, uint32_t token)
    : fd_(fd), slot_(slot), active_(active), delay_(delay < 0 ? 0 : delay), token_(token) {
    int one = 1;
    setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one));
    int tos = 0xB8; // DSCP EF: wifi xếp vào hàng "thoại" => ít trễ hơn
    setsockopt(fd_, IPPROTO_IP, IP_TOS, (const char*)&tos, sizeof(tos));
    if (udpPort > 0 && token != 0) {
        sockaddr_storage peer{};
        socklen_t pl = sizeof(peer);
        if (getpeername(fd_, (sockaddr*)&peer, &pl) == 0) {
            if (peer.ss_family == AF_INET) ((sockaddr_in*)&peer)->sin_port = htons((uint16_t)udpPort);
            else if (peer.ss_family == AF_INET6) ((sockaddr_in6*)&peer)->sin6_port = htons((uint16_t)udpPort);
            int u = socket(peer.ss_family, SOCK_DGRAM, 0);
            if (u >= 0) {
                setsockopt(u, IPPROTO_IP, IP_TOS, (const char*)&tos, sizeof(tos));
                sock_rcv_timeout(u, 200);
                if (connect(u, (sockaddr*)&peer, pl) == 0) udp_ = u; else sock_close(u);
            }
        }
    }
    needState_ = needState;
    master_ = (slot == 0);
    curActive_ = active | 1;
    // các khung đầu (trước khi phím đầu tiên kịp tới) coi như không bấm gì
    if (!needState) {
        for (uint32_t f = 0; f < (uint32_t)delay_; ++f) {
            Entry e; e.have = active_;
            inputs_[f] = e;
        }
    }
    nextSend_ = delay_;
    rx_ = std::thread([this] { recvLoop(); });
    if (udp_ >= 0) urx_ = std::thread([this] { udpLoop(); });
}

Netplay::~Netplay() {
    sendMsg(M_BYE, nullptr, 0);
    closed_ = true;
    shutdown(fd_, SHUT_RDWR);
    if (rx_.joinable()) rx_.join();
    if (urx_.joinable()) urx_.join();
    if (udp_ >= 0) sock_close(udp_);
    sock_close(fd_);
}

bool Netplay::readFully(uint8_t* p, size_t n) {
    while (n) {
        ssize_t r = recv(fd_, (char*)p, n, 0);
        if (r <= 0) { if (r < 0 && errno == EINTR) continue; return false; }
        p += r; n -= r;
    }
    return true;
}

bool Netplay::sendMsg(uint8_t type, const uint8_t* p, size_t n) {
    if (closed_.load()) return false;
#ifdef NETPLAY_TEST
    if (type == M_INPUT && getenv("NP_NO_TCP")) return true; // thử riêng đường UDP
#endif
    std::lock_guard<std::mutex> lk(sendMu_);
    uint8_t h[5];
    put32(h, (uint32_t)(n + 1));
    h[4] = type;
    auto sendAll = [this](const uint8_t* d, size_t len) {
        while (len) {
            ssize_t w = send(fd_, (const char*)d, len, MSG_NOSIGNAL);
            if (w <= 0) { if (w < 0 && errno == EINTR) continue; return false; }
            d += w; len -= w;
        }
        return true;
    };
    if (!sendAll(h, 5) || (n && !sendAll(p, n))) { closed_ = true; cv_.notify_all(); return false; }
    return true;
}

void Netplay::recvLoop() {
    std::vector<uint8_t> buf;
    while (!closed_.load()) {
        uint8_t h[4];
        if (!readFully(h, 4)) break;
        uint32_t len = get32(h);
        if (len == 0 || len > 64u * 1024 * 1024) break;
        buf.resize(len);
        if (!readFully(buf.data(), len)) break;
        uint8_t type = buf[0];
        const uint8_t* p = buf.data() + 1;
        size_t n = len - 1;
        std::lock_guard<std::mutex> lk(mu_);
        if (type == M_INPUT && n >= 9) {
            applyInput(get32(p), p[4], get32(p + 5));
        } else if (type == M_STATE_REQ) {
            stateReqs_.push_back(n >= 1 && buf[1] < 4 ? buf[1] : -1);
            stateReq_ = true;
        } else if (type == M_STATE && n >= 4) {
            stateFrame_ = get32(p);
            state_.assign(p + 4, p + n);
            havePendingState_ = true;
        } else if (type == M_LEFT && n >= 1) {
            int s = p[0];
            if (s > 0 && s < 4) {
                left_ |= (1 << s);
                leftFlag_[s] = true;
                leftAt_[s] = lastRecv_[s];
                if (master_) pendingDrops_.push_back(s);
            }
        } else if (type == M_PING && n >= 4) {
            // gói ping quay về: tính ngay tại đây (không chờ app đọc) => số đo đúng
            uint32_t sent = get32(p);
            uint32_t now = (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            int rtt = (int)((now - sent) / 1000);
            if (rtt >= 0 && rtt < 5000) {
                pingSamples_[pingN_++ % 5] = rtt;
                int k = pingN_ < 5 ? pingN_ : 5, best = 1 << 30;
                for (int i = 0; i < k; ++i) best = pingSamples_[i] < best ? pingSamples_[i] : best;
                ping_ = best; // lấy mức thấp nhất của 5 lần gần nhất (bỏ lần bị giật do wifi)
                cv_.notify_all();
                pendingReport_ = best;
            }
        } else if (type == M_OPTS && n >= 4) {
            // chủ phòng đổi cheat / DIP: lưu theo khung; báo app để hiện thông báo
            opts_[get32(p)] = std::string((const char*)p + 4, n - 4);
            if (inbox_.size() < 300) inbox_.emplace_back(buf.begin(), buf.end());
        } else if (type != M_BYE) { // phòng, chat… chuyển lên app
            if (inbox_.size() < 300) inbox_.emplace_back(buf.begin(), buf.end());
        }
        cv_.notify_all();
    }
    closed_ = true;
    cv_.notify_all();
}

void Netplay::applyInput(uint32_t f, int s, uint32_t m) {
    if (s < 0 || s > 3) return;
    if ((int64_t)f > lastRecv_[s]) lastRecv_[s] = f;
    if (f < base_) return; // khung đã chạy rồi (gói trùng TCP/UDP)
    Entry& e = inputs_[f];
    e.m[s] = m;
    e.have |= (1 << s);
}

// Gói UDP: 'F' 'N' kiểu slot token(4) khungĐầu(4) số(1) phím(4)...
void Netplay::sendUdpInputs() {
    if (udp_ < 0 || histN_ == 0) return;
    uint8_t p[13 + 4 * UDP_HIST];
    p[0] = 'F'; p[1] = 'N'; p[2] = 1; p[3] = (uint8_t)slot_;
    put32(p + 4, token_);
    put32(p + 8, histFirst_);
    p[12] = (uint8_t)histN_;
    for (int i = 0; i < histN_; ++i) put32(p + 13 + 4 * i, hist_[i]);
    send(udp_, (const char*)p, 13 + 4 * histN_, MSG_NOSIGNAL | MSG_DONTWAIT);
}

void Netplay::udpLoop() {
    uint8_t buf[1500];
    auto hello = [this] {
        uint8_t p[8] = {'F', 'N', 2, (uint8_t)(slot_ < 0 ? 255 : slot_)};
        put32(p + 4, token_);
        send(udp_, (const char*)p, 8, MSG_NOSIGNAL | MSG_DONTWAIT);
    };
    for (int i = 0; i < 3; ++i) hello();
    auto lastHello = std::chrono::steady_clock::now();
    while (!closed_.load()) {
        ssize_t n = recv(udp_, (char*)buf, sizeof(buf), 0);
        auto now = std::chrono::steady_clock::now();
        if (now - lastHello > std::chrono::milliseconds(1000)) { hello(); lastHello = now; }
        if (n < 13 || buf[0] != 'F' || buf[1] != 'N' || buf[2] != 1) continue;
        int s = buf[3];
        uint32_t first = get32(buf + 8);
        int cnt = buf[12];
        if (13 + 4 * cnt > n) continue;
        udpRx_.fetch_add(1);
        {
            std::lock_guard<std::mutex> lk(mu_);
            for (int i = 0; i < cnt; ++i) applyInput(first + i, s, get32(buf + 13 + 4 * i));
        }
        cv_.notify_all();
    }
}

uint8_t Netplay::activeAt(uint32_t f) {
    while (!ops_.empty() && ops_.front().frame <= f) {
        curActive_ = (uint8_t)((curActive_ | ops_.front().set) & ~ops_.front().clr) | 1;
        ops_.erase(ops_.begin());
    }
    return curActive_;
}

int Netplay::takeStateRequest() {
    std::lock_guard<std::mutex> lk(mu_);
    if (stateReqs_.empty()) return -2;
    int s = stateReqs_.front();
    stateReqs_.pop_front();
    return s;
}

void Netplay::addPlayer(int s) {
    if (!master_ || s <= 0 || s > 3) return;
    std::lock_guard<std::mutex> lk(mu_);
    // khung đầu tiên chưa ai chạy được (chưa gửi phím chủ phòng); cách lần rời trước ít nhất 2 giây
    uint32_t j = nextSend_;
    if (lastDrop_[s] && j < lastDrop_[s] + 120) j = lastDrop_[s] + 120;
    Op op{j, (uint8_t)(1 << s), 0};
    auto it = ops_.begin();
    while (it != ops_.end() && it->frame <= j) ++it;
    ops_.insert(it, op);
}

bool Netplay::popMsg(std::vector<uint8_t>& out) {
    std::lock_guard<std::mutex> lk(mu_);
    if (inbox_.empty()) return false;
    out.swap(inbox_.front());
    inbox_.pop_front();
    return true;
}

bool Netplay::step(uint32_t frame, uint32_t localMask, uint32_t out[4]) {
    localMask &= 0x07FFFFFFu;
    {
        auto now = std::chrono::steady_clock::now();
        if (now - lastPing_ > std::chrono::milliseconds(1000)) {
            lastPing_ = now;
            uint8_t p[4];
            put32(p, (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(now.time_since_epoch()).count());
            sendMsg(M_PING, p, 4);
            int rep = pendingReport_.exchange(-1);
            if (rep >= 0) { uint8_t r[2] = {(uint8_t)rep, (uint8_t)(rep >> 8)}; sendMsg(M_REPORT, r, 2); }
        }
    }
    // chủ phòng: xử lý người vừa rời => thôi chờ phím của họ từ khung chưa gửi
    if (master_) {
        std::lock_guard<std::mutex> lk(mu_);
        while (!pendingDrops_.empty()) {
            int s = pendingDrops_.front();
            pendingDrops_.pop_front();
            uint32_t j = nextSend_;
            // bỏ lượt "vào" chưa tới của slot này
            for (auto it = ops_.begin(); it != ops_.end();) {
                if (it->frame >= j && (it->set & (1 << s))) it = ops_.erase(it); else ++it;
            }
            Op op{j, 0, (uint8_t)(1 << s)};
            auto it = ops_.begin();
            while (it != ops_.end() && it->frame <= j) ++it;
            ops_.insert(it, op);
            lastDrop_[s] = j;
        }
    }
    // gửi phím của mình cho khung frame+delay (phím có hiệu lực sau `delay` khung => che độ trễ mạng)
    if (slot_ >= 0 && slot_ < 4) {
        bool sentNew = false;
        while (nextSend_ <= frame + (uint32_t)delay_) {
            uint32_t m = localMask;
            {
                std::lock_guard<std::mutex> lk(mu_);
                if (master_) {
                    m |= (uint32_t)activeAt(nextSend_) << 28;
                    if (opts_.count(nextSend_)) m |= OPT_FLAG;
                }
                Entry& e = inputs_[nextSend_];
                e.m[slot_] = m;
                e.have |= (1 << slot_);
                if ((int64_t)nextSend_ > lastRecv_[slot_]) lastRecv_[slot_] = nextSend_;
            }
            uint8_t p[9];
            put32(p, nextSend_);
            p[4] = (uint8_t)slot_;
            put32(p + 5, m);
            sendMsg(M_INPUT, p, sizeof(p));
            // lịch sử cho gói UDP
            if (histN_ == UDP_HIST) { memmove(hist_, hist_ + 1, sizeof(uint32_t) * (UDP_HIST - 1)); --histN_; ++histFirst_; }
            if (histN_ == 0) histFirst_ = nextSend_;
            hist_[histN_++] = m;
            ++nextSend_;
            sentNew = true;
        }
        // gửi UDP mỗi khung mới; khi đang phải chờ thì gửi lại (rất rẻ) để bù gói bị mất
        if (sentNew || stalls_.load() % 4 == 0) sendUdpInputs();
    }
    std::lock_guard<std::mutex> lk(mu_);
    auto it = inputs_.find(frame);
    const bool closed = closed_.load();
    // cần phím chủ phòng trước (trong đó có danh sách người đang chơi ở khung này)
    if (it == inputs_.end() || !(it->second.have & 1)) {
        if (!closed) { stalls_.fetch_add(1); return false; }
        // mất kết nối: chơi tiếp một mình, người khác coi như không bấm
        for (int i = 0; i < 4; ++i) out[i] = 0;
        if (it != inputs_.end()) inputs_.erase(inputs_.begin(), std::next(it));
        if (slot_ >= 0) out[slot_] = localMask;
        base_ = frame + 1;
        return true;
    }
    Entry& e = it->second;
    // chủ phòng đổi cheat / DIP ở khung này: phải có gói tuỳ chọn rồi mới chạy (gói phím có thể tới trước qua UDP)
    haveFrameOpts_ = false;
    if (e.m[0] & OPT_FLAG) {
        auto o = opts_.find(frame);
        if (o == opts_.end()) {
            if (!closed) { stalls_.fetch_add(1); return false; }
        } else {
            frameOpts_ = o->second;
            haveFrameOpts_ = true;
        }
    }
    const uint8_t need = (uint8_t)(((e.m[0] >> 28) & 0xF) | 1);
    uint8_t ok = e.have & need;
    for (int s = 1; s < 4; ++s) {
        const uint8_t bit = (uint8_t)(1 << s);
        if (!(need & bit) || (ok & bit)) continue;
        // người vừa rời: các khung sau phím cuối cùng của họ coi như không bấm (máy nào cũng giống nhau)
        if (leftFlag_[s] && (leftAt_[s] < 0 || (int64_t)frame > leftAt_[s])) { ok |= bit; e.m[s] = 0; e.have &= ~bit; }
    }
    if (ok != need) {
        if (!closed) { stalls_.fetch_add(1); return false; }
        ok = need;
    }
    for (int i = 0; i < 4; ++i) out[i] = ((need & (1 << i)) && (e.have & (1 << i))) ? (e.m[i] & 0x07FFFFFFu) : 0;
    // bộ tuỳ chọn cũ không cần nữa (giữ bản mới nhất cho người vào sau)
    while (opts_.size() > 1 && std::next(opts_.begin())->first <= frame) opts_.erase(opts_.begin());
    // chủ phòng đã thôi chờ người rời => bỏ cờ (slot có thể có người mới vào sau)
    for (int s = 1; s < 4; ++s) if (leftFlag_[s] && !(need & (1 << s))) { leftFlag_[s] = false; left_ &= ~(1 << s); }
    inputs_.erase(inputs_.begin(), std::next(it));
    base_ = frame + 1;
    return true;
}

void Netplay::waitData(int ms) {
    std::unique_lock<std::mutex> lk(mu_);
    cv_.wait_for(lk, std::chrono::milliseconds(ms));
}

bool Netplay::takeState(std::vector<uint8_t>& out, uint32_t& frame) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!havePendingState_) return false;
    havePendingState_ = false;
    out.swap(state_);
    frame = stateFrame_;
    // phím cũ hơn trạng thái không cần nữa
    inputs_.erase(inputs_.begin(), inputs_.lower_bound(frame));
    base_ = frame;
    nextSend_ = frame;   // gửi phím từ khung này trở đi
    // tuỳ chọn của chủ phòng đang có hiệu lực tại khung trạng thái (cheat / DIP không nằm trong trạng thái game)
    haveStateOpts_ = false;
    for (auto& o : opts_) if (o.first <= frame) { stateOpts_ = o.second; haveStateOpts_ = true; }
    histN_ = 0;
    needState_ = false;
    return true;
}

void Netplay::sendState(uint32_t frame, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> p(4 + data.size());
    put32(p.data(), frame);
    if (!data.empty()) memcpy(p.data() + 4, data.data(), data.size());
    sendMsg(M_STATE, p.data(), p.size());
}

void Netplay::sendOptions(const std::string& text) {
    if (!master_) return;
    uint32_t f;
    {
        std::lock_guard<std::mutex> lk(mu_);
        f = nextSend_;          // phím của khung này chưa gửi => mọi máy chưa ai chạy tới
        opts_[f] = text;
    }
    std::vector<uint8_t> p(4 + text.size());
    put32(p.data(), f);
    if (!text.empty()) memcpy(p.data() + 4, text.data(), text.size());
    sendMsg(M_OPTS, p.data(), p.size());
}

bool Netplay::takeFrameOptions(std::string& out) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!haveFrameOpts_) return false;
    haveFrameOpts_ = false;
    out.swap(frameOpts_);
    return true;
}

bool Netplay::takeStateOptions(std::string& out) {
    std::lock_guard<std::mutex> lk(mu_);
    if (!haveStateOpts_) return false;
    haveStateOpts_ = false;
    out.swap(stateOpts_);
    return true;
}

void Netplay::resendOptions(uint32_t frame) {
    if (!master_) return;
    uint32_t f = 0;
    std::string text;
    bool have = false;
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (auto& o : opts_) if (o.first <= frame) { f = o.first; text = o.second; have = true; }
    }
    if (!have) return;
    std::vector<uint8_t> p(4 + text.size());
    put32(p.data(), f);
    if (!text.empty()) memcpy(p.data() + 4, text.data(), text.size());
    sendMsg(M_OPTS, p.data(), p.size());
}
