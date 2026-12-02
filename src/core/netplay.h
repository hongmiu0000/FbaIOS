// Chơi online kiểu "lockstep": mọi máy chạy cùng game từ cùng khung hình, chỉ gửi phím bấm.
// Máy chủ trung gian (tools/server/FbaServer.java) chuyển tiếp phím của từng người chơi tới mọi máy.
//
// Vào giữa trận: chủ phòng (slot 0) ghi "ai đang chơi" vào 4 bit cao (28..31) của phím mình ở MỖI khung.
// Mọi máy đọc các bit đó để biết khung này cần chờ phím của ai => ai vào/ra ở khung nào là giống hệt
// nhau trên mọi máy (không lệch trận). Người mới vào nhận trạng thái game từ chủ phòng rồi chạy tiếp.
#pragma once

#include <atomic>
#include <chrono>
#include <deque>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class Netplay {
public:
    // Kiểu gói tin (khớp với máy chủ)
    enum : uint8_t { M_INPUT = 10, M_STATE_REQ = 11, M_STATE = 12, M_LEFT = 13, M_PING = 15, M_REPORT = 16, M_OPTS = 17, M_BYE = 20 };
    /** Bit trong phím chủ phòng: khung này đổi cheat / DIP (mọi máy chờ tới khi có gói M_OPTS của khung đó). */
    static constexpr uint32_t OPT_FLAG = 1u << 27;

    /** fd: socket TCP đã qua phòng chờ; slot: 0..3 hoặc -1 nếu chỉ xem; active: bit các slot đang chơi. */
    Netplay(int fd, int slot, uint8_t active, int delay, bool needState, int udpPort = 0, uint32_t token = 0);
    ~Netplay();

    /**
     * Gọi trên luồng giả lập trước khi chạy khung `frame`.
     * Trả về true và điền phím 4 người chơi khi đã đủ phím của khung này; false = còn chờ mạng.
     */
    bool step(uint32_t frame, uint32_t localMask, uint32_t out[4]);

    /** Chờ có dữ liệu mới từ mạng (tối đa ms). */
    void waitData(int ms);

    // Người xem vào giữa chừng: nhận trạng thái game từ người chơi
    bool waitingState() const { return needState_.load(); }
    bool takeState(std::vector<uint8_t>& out, uint32_t& frame);

    // Máy chủ xin trạng thái game (để gửi cho người xem mới)
    /** -2 = không có; -1 = người xem mới; 0..3 = người chơi mới vào slot đó. */
    int takeStateRequest();
    /** Chủ phòng: cho slot s bắt đầu chơi từ khung đầu tiên chưa gửi phím (gọi ngay sau sendState). */
    void addPlayer(int s);
    void sendState(uint32_t frame, const std::vector<uint8_t>& data);

    bool closed() const { return closed_.load(); }
    int slot() const { return slot_; }
    uint8_t leftMask() const { return left_.load(); }
    /** Số khung đang phải chờ người khác (để hiển thị "mạng chậm"). */
    uint32_t stalls() const { return stalls_.load(); }
    /** Đường UDP nhanh đang hoạt động (đã nhận được gói UDP). */
    bool udpOk() const { return udpRx_.load() > 0; }
    /** Ping thật tới máy chủ (ms), đo ngay trên luồng nhận mạng; -1 = chưa đo. */
    int pingMs() const { return ping_.load(); }

    // Gói tin khác (phòng, chat, thông báo…) chuyển lên app: out[0] = kiểu, sau đó là dữ liệu
    bool popMsg(std::vector<uint8_t>& out);
    void sendRaw(uint8_t type, const uint8_t* p, size_t n) { sendMsg(type, p, n); }

    // Cheat / DIP khi chơi online: chủ phòng đổi => áp dụng ở CÙNG một khung trên mọi máy
    /** Chủ phòng (gọi trên luồng giả lập): gửi bộ tuỳ chọn mới, áp dụng ở khung chưa gửi phím đầu tiên. */
    void sendOptions(const std::string& text);
    /** Sau step() == true: tuỳ chọn cần áp dụng ngay trước khung vừa lấy phím (rỗng = không có). */
    bool takeFrameOptions(std::string& out);
    /** Sau takeState(): bộ tuỳ chọn mới nhất (khung <= khung trạng thái) để áp dụng ngay. */
    bool takeStateOptions(std::string& out);
    /** Chủ phòng: gửi lại bộ tuỳ chọn đang có hiệu lực ở khung `frame` (ngay trước khi gửi trạng thái cho người mới vào). */
    void resendOptions(uint32_t frame);

private:
    struct Entry { uint8_t have = 0; uint32_t m[4] = {0, 0, 0, 0}; };

    void recvLoop();
    bool sendMsg(uint8_t type, const uint8_t* p, size_t n);
    bool readFully(uint8_t* p, size_t n);
    void udpLoop();
    void sendUdpInputs();
    void applyInput(uint32_t f, int s, uint32_t m); // gọi khi đang giữ mu_
    uint8_t activeAt(uint32_t f);                    // chủ phòng: ai đang chơi ở khung f (giữ mu_)

    int fd_;
    int slot_;
    uint8_t active_;
    int delay_;
    std::atomic<uint8_t> left_{0};
    std::atomic<bool> closed_{false};
    std::atomic<bool> needState_{false};
    std::atomic<bool> stateReq_{false};
    std::atomic<uint32_t> stalls_{0};
    uint32_t nextSend_ = 0;

    std::mutex mu_;
    std::condition_variable cv_;
    std::map<uint32_t, Entry> inputs_;
    bool havePendingState_ = false;
    uint32_t stateFrame_ = 0;
    std::vector<uint8_t> state_;

    std::mutex sendMu_;
    std::thread rx_;

    // đường UDP: mỗi gói mang phím của tối đa UDP_HIST khung gần nhất => mất gói không phải chờ gửi lại
    static constexpr int UDP_HIST = 8;
    int udp_ = -1;
    uint32_t token_ = 0;
    std::thread urx_;
    std::atomic<uint32_t> udpRx_{0};
    uint32_t hist_[UDP_HIST] = {0};
    uint32_t histFirst_ = 0;   // khung của hist_[0]
    int histN_ = 0;
    uint32_t base_ = 0;        // khung nhỏ nhất còn cần (khung cũ hơn bỏ qua)

    // vào/ra giữa trận
    bool master_ = false;                    // máy này là chủ phòng
    uint8_t curActive_ = 1;                  // chủ phòng: bit người chơi ở khung đã gửi gần nhất
    struct Op { uint32_t frame; uint8_t set, clr; };
    std::vector<Op> ops_;                    // chủ phòng: thay đổi người chơi theo khung (sắp theo khung)
    uint32_t lastDrop_[4] = {0, 0, 0, 0};
    std::deque<int> stateReqs_;
    std::deque<int> pendingDrops_;
    bool leftFlag_[4] = {false, false, false, false};
    int64_t leftAt_[4] = {-1, -1, -1, -1};   // khung cuối nhận được của người vừa rời
    int64_t lastRecv_[4] = {-1, -1, -1, -1};
    std::deque<std::vector<uint8_t>> inbox_;
    std::atomic<int> ping_{-1};
    std::atomic<int> pendingReport_{-1};
    std::chrono::steady_clock::time_point lastPing_{};
    int pingSamples_[5] = {0, 0, 0, 0, 0};
    int pingN_ = 0;
    std::map<uint32_t, std::string> opts_;   // khung -> bộ tuỳ chọn (cheat/DIP) của chủ phòng
    std::string frameOpts_;
    bool haveFrameOpts_ = false;
    std::string stateOpts_;
    bool haveStateOpts_ = false;
};
