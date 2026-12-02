#include "lobby.h"

#include <chrono>

namespace fba {

std::string Proto::statusText(int status, const std::string& room) {
    switch (status) {
        case 1: return "đang chơi · phòng " + room;
        case 2: return "đang xem · phòng " + room;
        case 3: return "offline";
        default: return "ở sảnh chờ";
    }
}

ChatMsg parseChat(Reader& r) {
    ChatMsg m;
    m.ch = r.u8(); m.fromUid = r.str(); m.fromName = r.str(); m.fromAvatar = r.str(); m.to = r.str(); m.text = r.str();
    m.time = r.u32();
    return m;
}

std::vector<UserItem> parseUsers(Reader& r) {
    std::vector<UserItem> l(r.u16());
    for (auto& u : l) {
        u.uid = r.str(); u.name = r.str(); u.avatar = r.str(); u.status = r.u8(); u.room = r.str();
        u.isFriend = r.u8() != 0; u.guest = r.u8() != 0;
        int fl = r.u8();
        u.admin = fl & 1; u.muted = fl & 2; u.renameOk = fl & 4;
    }
    return l;
}

void Lobby::login(const std::string& server, int kind, const std::string& value, const std::string& pass, const std::string& display) {
    close();
    closing_ = false;
    server_ = server;
    {
        std::lock_guard<std::mutex> lk(mu_);
        err_.clear(); me_ = Me{}; rooms_.clear(); info_.clear(); users_.clear(); friends_.clear(); requests_.clear();
        chat_.clear(); pm_.clear(); unread_.clear(); adminList_.clear(); avatarWait_.clear();
    }
    state_ = CONNECTING;
    th_ = std::thread([=] { run(kind, value, pass, display); });
}

void Lobby::close() {
    closing_ = true;
    int fd = fd_.exchange(-1);
    if (fd >= 0) { shutdownSocket(fd); closeSocket(fd); }
    if (th_.joinable()) th_.join();
    if (ping_.joinable()) ping_.join();
    if (state_ != FAILED) state_ = OFF;
}

bool Lobby::send(int type, const std::vector<uint8_t>& p) {
    std::lock_guard<std::mutex> lk(sendMu_);
    int fd = fd_.load();
    return fd >= 0 && sendFrame(fd, type, p);
}

void Lobby::chat(int ch, const std::string& to, const std::string& text) {
    if (state_ != ONLINE) return;
    Writer w; w.u8(ch).str(to).str(text);
    send(Proto::CHAT, w.b);
}
void Lobby::friendAdd(const std::string& uid) { Writer w; w.str(uid); send(Proto::FRIEND_ADD, w.b); }
void Lobby::friendRemove(const std::string& uid) { Writer w; w.str(uid); send(Proto::FRIEND_REMOVE, w.b); }
void Lobby::history(const std::string& uid) { Writer w; w.str(uid); send(Proto::HISTORY, w.b); }
void Lobby::setName(const std::string& n) { Writer w; w.str(n); send(Proto::SET_NAME, w.b); }
void Lobby::setPass(const std::string& o, const std::string& n) { Writer w; w.str(o).str(n); send(Proto::SET_PASS, w.b); }
void Lobby::setAvatar(const std::string& jpeg) { send(Proto::SET_AVATAR, std::vector<uint8_t>(jpeg.begin(), jpeg.end())); }
void Lobby::admin(int action, const std::string& uid, int hours) { Writer w; w.u8(action).str(uid).u32((uint32_t)hours); send(Proto::ADMIN, w.b); }

void Lobby::requestAvatar(const std::string& id) {
    if (state_ != ONLINE || id.empty()) return;
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (avatarWait_.count(id)) return;
        avatarWait_.insert(id);
    }
    Writer w; w.str(id);
    send(Proto::AVATAR_GET, w.b);
}

void Lobby::requestRoomInfo(const std::string& code) {
    { std::lock_guard<std::mutex> lk(mu_); info_[code] = RoomInfo{}; }
    Writer w; w.str(code);
    if (!send(Proto::ROOM_INFO, w.b)) { std::lock_guard<std::mutex> lk(mu_); info_[code].done = true; }
}

void Lobby::run(int kind, std::string value, std::string pass, std::string display) {
    std::string err;
    int fd = tcpConnect(server_, err);
    if (fd < 0) { std::lock_guard<std::mutex> lk(mu_); err_ = err; state_ = FAILED; return; }
    fd_ = fd;
    Writer a; a.u8(kind).str(value).u32(Proto::VERSION).str(pass).str(display);
    send(Proto::AUTH, a.b);
    // giữ kết nối: ping mỗi 20 giây
    ping_ = std::thread([this] {
        int t = 0;
        while (!closing_.load() && fd_.load() >= 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            if (++t % 80 == 0) { Writer w; w.u32(0); send(Proto::PING, w.b); }
        }
    });
    std::vector<uint8_t> b;
    bool gotMe = false;
    while (!closing_.load() && readFrame(fd, b)) {
        Reader r(b);
        switch (b[0]) {
            case Proto::ME: {
                Me m;
                m.uid = r.str(); m.name = r.str(); m.avatar = r.str(); std::string sess = r.str(); m.guest = r.u8() != 0; m.login = r.str();
                m.admin = r.u8() != 0;
                m.canRename = r.u8() != 0;
                bool first = false;
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    m.session = sess.empty() ? me_.session : sess;
                    me_ = m;
                    if (!gotMe) { gotMe = true; first = true; state_ = ONLINE; }
                }
                if (first) send(Proto::LOBBY_ON, {});   // lần đầu: vào sảnh (nhận phòng, người online, bạn bè, chat)
                break;
            }
            case Proto::ERROR: {
                std::string t = r.str();
                std::lock_guard<std::mutex> lk(mu_);
                if (!gotMe) err_ = t; else notices_.push_back(t);
                break;
            }
            case Proto::NOTICE: { std::string t = r.str(); std::lock_guard<std::mutex> lk(mu_); notices_.push_back(t); break; }
            case Proto::ROOMLIST: {
                std::vector<RoomItem> l(r.u16());
                for (auto& it : l) {
                    it.code = r.str(); it.game = r.str(); it.title = r.str(); it.host = r.str(); it.hostAvatar = r.str();
                    it.players = r.u8(); it.started = r.u8() != 0; it.spectators = r.u16(); it.locked = r.u8() != 0; it.names = r.str();
                }
                std::lock_guard<std::mutex> lk(mu_);
                rooms_ = std::move(l);
                break;
            }
            case Proto::USERS: {
                auto l = parseUsers(r);
                std::lock_guard<std::mutex> lk(mu_);
                users_ = std::move(l);
                break;
            }
            case Proto::FRIENDS: {
                std::vector<Friend> f(r.u16());
                for (auto& x : f) { x.uid = r.str(); x.name = r.str(); x.avatar = r.str(); x.online = r.u8() != 0; x.status = r.u8(); x.room = r.str(); }
                std::vector<UserItem> q(r.u16());
                for (auto& x : q) { x.uid = r.str(); x.name = r.str(); x.avatar = r.str(); }
                std::lock_guard<std::mutex> lk(mu_);
                friends_ = std::move(f); requests_ = std::move(q);
                break;
            }
            case Proto::ROOM_INFO_RES: {
                std::string code = r.str();
                RoomInfo in; in.done = true; in.found = r.u8() != 0;
                if (in.found) { in.game = r.str(); in.title = r.str(); in.locked = r.u8() != 0; in.dat = r.blob(); }
                std::lock_guard<std::mutex> lk(mu_);
                info_[code] = in;
                break;
            }
            case Proto::CHATMSG: {
                ChatMsg m = parseChat(r);
                std::lock_guard<std::mutex> lk(mu_);
                if (m.ch == Proto::CH_LOBBY) {
                    chat_.push_back(m);
                    while (chat_.size() > 100) chat_.pop_front();
                } else if (m.ch == Proto::CH_PRIVATE) {
                    std::string other = m.fromUid == me_.uid ? m.to : m.fromUid;
                    pm_[other].push_back(m);
                    if (m.fromUid != me_.uid && openPm_ != other) unread_[other]++;
                }
                chatSerial_++;
                break;
            }
            case Proto::HISTORY_RES: {
                std::string uid = r.str();
                int n = r.u16();
                std::vector<ChatMsg> l;
                for (int i = 0; i < n && r.more(2); ++i) {
                    size_t len = (size_t)r.u16();
                    if (len > r.n - r.p) break;
                    std::vector<uint8_t> sub(r.b + r.p, r.b + r.p + len);
                    r.p += len;
                    Reader rr(sub, 0);
                    l.push_back(parseChat(rr));
                }
                std::lock_guard<std::mutex> lk(mu_);
                pm_[uid] = std::move(l);
                chatSerial_++;
                break;
            }
            case Proto::INVITE_MSG: {
                Invite in;
                in.fromUid = r.str(); in.fromName = r.str(); in.fromAvatar = r.str(); in.code = r.str(); in.game = r.str(); in.title = r.str();
                in.locked = r.u8() != 0;
                std::lock_guard<std::mutex> lk(mu_);
                invites_.push_back(in);
                break;
            }
            case Proto::AVATAR_DATA: {
                std::string id = r.str();
                uint32_t n = r.u32();
                std::string data;
                if (n > 0 && r.p + n <= r.n) data.assign((const char*)r.b + r.p, n);
                std::lock_guard<std::mutex> lk(mu_);
                avatarWait_.erase(id);
                avatars_.push_back({id, data});
                break;
            }
            case Proto::ADMIN_LIST: {
                std::vector<AdminEntry> l(r.u16());
                for (auto& e : l) {
                    e.uid = r.str(); e.name = r.str(); e.login = r.str(); e.avatar = r.str(); e.banned = r.u8() != 0;
                    e.banUntil = r.u32(); e.muted = r.u8() != 0;
                }
                std::lock_guard<std::mutex> lk(mu_);
                adminList_ = std::move(l);
                break;
            }
            default: break;
        }
    }
    int old = fd_.exchange(-1);
    if (old >= 0) closeSocket(old);
    if (!closing_.load()) {
        std::lock_guard<std::mutex> lk(mu_);
        if (err_.empty()) err_ = gotMe ? "Mất kết nối máy chủ" : "Máy chủ đóng kết nối";
        state_ = FAILED;
    }
}

}  // namespace fba
