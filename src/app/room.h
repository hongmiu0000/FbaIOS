// Kết nối phòng chơi (giống NetClient bên Android). Nhận gói GO => giao socket cho engine (lockstep).
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fba {

struct RoomState {
    std::string code, game, title;
    bool started = false, isHost = false;
    int mySlot = -1, spectators = 0;
    std::string names[4];
    int pings[4] = {-1, -1, -1, -1};
};

struct GoInfo { int slot = -1, active = 0, delay = 0, udpPort = 0; bool needState = false; uint32_t token = 0; };

class RoomConn {
public:
    ~RoomConn() { close(); }
    struct Params {
        std::string server, session, game, fingerprint, title, password, code /* rỗng = tạo phòng */, dat;
        bool spectator = false;
        bool record = false;   // máy chủ ghi trận (game đối kháng) để xem lại
        int delay = 3, maxPlayers = 0;
    };
    void start(const Params& p);
    void close();

    enum State { OFF, CONNECTING, WAITING, GO, FAILED };
    State state() const { return state_.load(); }
    std::string error() { std::lock_guard<std::mutex> lk(mu_); return err_; }
    RoomState room() { std::lock_guard<std::mutex> lk(mu_); return room_; }
    int pingMs() const { return ping_.load(); }
    /** Sau khi state()==GO: lấy socket (một lần) để giao cho engine. */
    int takeSocket(GoInfo& go);

private:
    void run(Params p);
    bool send(int type, const std::vector<uint8_t>& b);

    std::atomic<State> state_{OFF};
    std::atomic<int> fd_{-1}, ping_{-1};
    std::atomic<bool> closing_{false}, handed_{false};
    std::thread th_, pinger_;
    std::mutex mu_, sendMu_;
    std::string err_;
    RoomState room_;
    GoInfo go_;
};

}  // namespace fba
