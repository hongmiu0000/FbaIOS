// Kết nối sảnh chờ (giống LobbyClient bên Android): đăng nhập, phòng, người online, bạn bè, chat sảnh + tin riêng,
// lời mời, đổi tên / mật khẩu / ảnh đại diện, quản trị.
#pragma once
#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "util.h"

namespace fba {

namespace Proto {
constexpr int VERSION = 2;
constexpr int ROOM = 5, ERROR = 6, PING = 15;
constexpr int AUTH = 30, ME = 31, LOBBY_ON = 32, LOBBY_OFF = 33, ROOMLIST = 34, USERS = 35, FRIENDS = 36;
constexpr int CHAT = 40, CHATMSG = 41, FRIEND_ADD = 42, FRIEND_REMOVE = 44, HISTORY = 45, HISTORY_RES = 46, NOTICE = 47;
constexpr int SET_NAME = 48, SET_PASS = 49, SET_AVATAR = 50, AVATAR_GET = 51, AVATAR_DATA = 52;
constexpr int ROOM_INFO = 53, ROOM_INFO_RES = 54, INVITE = 55, INVITE_MSG = 56, USERS_REQ = 57;
constexpr int ADMIN = 60, ADMIN_LIST = 61;
constexpr int AUTH_GUEST = 1, AUTH_SESSION = 2, AUTH_REGISTER = 3, AUTH_LOGIN = 4;
constexpr int CH_LOBBY = 0, CH_ROOM = 1, CH_PRIVATE = 2;
constexpr int ADM_MUTE = 1, ADM_UNMUTE = 2, ADM_BAN = 3, ADM_UNBAN = 4, ADM_DELETE = 5, ADM_LIST = 6, ADM_KICK = 7, ADM_ALLOW_RENAME = 8;
std::string statusText(int status, const std::string& room);
}  // namespace Proto

struct Me { std::string uid, name, avatar, session, login; bool admin = false, guest = false, canRename = false; };
struct RoomItem { std::string code, game, title, host, hostAvatar, names; int players = 0, spectators = 0; bool started = false, locked = false; };
struct RoomInfo { bool done = false, found = false, locked = false; std::string game, title, dat; };
struct UserItem { std::string uid, name, avatar, room; int status = 0; bool isFriend = false, guest = false, admin = false, muted = false, renameOk = false; };
struct Friend { std::string uid, name, avatar, room; bool online = false; int status = 0; };
struct ChatMsg { int ch = 0; std::string fromUid, fromName, fromAvatar, to, text; uint32_t time = 0; };
struct Invite { std::string fromUid, fromName, fromAvatar, code, game, title; bool locked = false; };
struct AdminEntry { std::string uid, name, login, avatar; bool banned = false, muted = false; uint32_t banUntil = 0; };
/** Chat cũ dùng tên này (chat sảnh). */
using ChatLine = ChatMsg;

ChatMsg parseChat(Reader& r);
std::vector<UserItem> parseUsers(Reader& r);

class Lobby {
public:
    ~Lobby() { close(); }
    /** kind = Proto::AUTH_LOGIN / AUTH_REGISTER / AUTH_SESSION. Chạy nền, kết quả xem state(). */
    void login(const std::string& server, int kind, const std::string& value, const std::string& pass = "", const std::string& display = "");
    void close();
    void sendChat(const std::string& text) { chat(Proto::CH_LOBBY, "", text); }
    void chat(int ch, const std::string& to, const std::string& text);
    void friendAdd(const std::string& uid);
    void friendRemove(const std::string& uid);
    void history(const std::string& uid);
    void setName(const std::string& n);
    void setPass(const std::string& oldp, const std::string& newp);
    void setAvatar(const std::string& jpeg);
    void admin(int action, const std::string& uid = "", int hours = 0);
    /** Xin ảnh đại diện "av:<uid>:<bản>" (kết quả qua takeAvatars). */
    void requestAvatar(const std::string& id);
    /** Hỏi thông tin phòng (dat chủ phòng dùng). Kết quả: roomInfo(code).done */
    void requestRoomInfo(const std::string& code);

    enum State { OFF, CONNECTING, ONLINE, FAILED };
    State state() const { return state_.load(); }
    bool online() const { return state_.load() == ONLINE; }
    std::string error() { std::lock_guard<std::mutex> lk(mu_); return err_; }
    Me me() { std::lock_guard<std::mutex> lk(mu_); return me_; }
    std::vector<RoomItem> rooms() { std::lock_guard<std::mutex> lk(mu_); return rooms_; }
    std::vector<UserItem> users() { std::lock_guard<std::mutex> lk(mu_); return users_; }
    std::vector<Friend> friends() { std::lock_guard<std::mutex> lk(mu_); return friends_; }
    std::vector<UserItem> requests() { std::lock_guard<std::mutex> lk(mu_); return requests_; }
    std::vector<AdminEntry> adminList() { std::lock_guard<std::mutex> lk(mu_); return adminList_; }
    RoomInfo roomInfo(const std::string& code) { std::lock_guard<std::mutex> lk(mu_); auto it = info_.find(code); return it == info_.end() ? RoomInfo{} : it->second; }
    std::vector<ChatMsg> chat() { std::lock_guard<std::mutex> lk(mu_); return std::vector<ChatMsg>(chat_.begin(), chat_.end()); }
    std::vector<ChatMsg> pm(const std::string& uid) { std::lock_guard<std::mutex> lk(mu_); auto it = pm_.find(uid); return it == pm_.end() ? std::vector<ChatMsg>{} : it->second; }
    std::vector<std::string> takeNotices() { std::lock_guard<std::mutex> lk(mu_); auto n = notices_; notices_.clear(); return n; }
    std::vector<Invite> takeInvites() { std::lock_guard<std::mutex> lk(mu_); auto n = invites_; invites_.clear(); return n; }
    std::vector<std::pair<std::string, std::string>> takeAvatars() { std::lock_guard<std::mutex> lk(mu_); auto n = avatars_; avatars_.clear(); return n; }
    std::string server() const { return server_; }

    // tin nhắn riêng chưa đọc
    int unread(const std::string& uid) { std::lock_guard<std::mutex> lk(mu_); auto it = unread_.find(uid); return it == unread_.end() ? 0 : it->second; }
    int unreadTotal() { std::lock_guard<std::mutex> lk(mu_); int s = 0; for (auto& [k, v] : unread_) s += v; return s; }
    void setOpenPm(const std::string& uid) { std::lock_guard<std::mutex> lk(mu_); openPm_ = uid; if (!uid.empty()) unread_.erase(uid); }
    /** Tăng mỗi khi có tin mới (để cuộn xuống cuối). */
    uint32_t chatSerial() const { return chatSerial_.load(); }

private:
    void run(int kind, std::string value, std::string pass, std::string display);
    bool send(int type, const std::vector<uint8_t>& p);

    std::atomic<State> state_{OFF};
    std::atomic<int> fd_{-1};
    std::atomic<bool> closing_{false};
    std::atomic<uint32_t> chatSerial_{0};
    std::thread th_, ping_;
    std::mutex mu_, sendMu_;
    std::string err_, server_;
    Me me_;
    std::vector<RoomItem> rooms_;
    std::vector<UserItem> users_, requests_;
    std::vector<Friend> friends_;
    std::vector<AdminEntry> adminList_;
    std::map<std::string, RoomInfo> info_;
    std::deque<ChatMsg> chat_;
    std::map<std::string, std::vector<ChatMsg>> pm_;
    std::map<std::string, int> unread_;
    std::string openPm_;
    std::vector<std::string> notices_;
    std::vector<Invite> invites_;
    std::vector<std::pair<std::string, std::string>> avatars_;
    std::set<std::string> avatarWait_;
};

}  // namespace fba
