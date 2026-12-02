// Voice trong phòng (nhấn giữ để nói) — tương thích VoiceChat.kt bên Android:
// micro 16 kHz mono, khung 20 ms, nén Opus ~20 kbit/s; gửi UDP tới máy chủ (gói "FV"), UDP bị chặn thì đi kết nối TCP riêng.
// Mã người nói: 0..3 = PL1..PL4, 4+i = người xem thứ i.
#pragma once
#include <SDL.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace fba {

class VoiceChat {
public:
    ~VoiceChat() { stop(); }
    /** host = máy chủ, udpPort / token từ gói GO, tcpPort = cổng TCP máy chủ (đường dự phòng). */
    void start(const std::string& host, int udpPort, uint32_t token, int tcpPort);
    void stop();
    bool running() const { return running_.load(); }

    /** Nhấn giữ để nói. false = không mở được micro (xem lastError). */
    bool startTalk();
    void stopTalk();
    /** Đưa PCM 16 kHz mono vào thẳng bộ nén (thử nghiệm, không cần micro). */
    void feedPcm(const int16_t* pcm, int n);
    bool talking() const { return talking_.load(); }
    int micLevel() const { return micLevel_.load(); }

    float volume = 1.f;
    std::atomic<bool> muteAll{false};
    std::set<int> muted;                        // mã người bị tắt tiếng (luồng giao diện)
    std::mutex mutedMu;
    /** Người đang nói (nghe thấy trong 0,6 giây gần nhất). */
    std::vector<int> speaking();
    std::string takeError() { std::lock_guard<std::mutex> lk(mu_); std::string e = err_; err_.clear(); return e; }
    bool udpOk() const { return udpOk_.load(); }
    bool tcpOk() const { return tcpOk_.load(); }

private:
    struct Peer {
        void* dec = nullptr;                    // OpusDecoder*
        std::deque<int16_t> buf;                // PCM chờ phát (16 kHz mono)
        int lastSeq = -1;
        uint32_t lastHeard = 0;
        bool primed = false;
    };
    void recvLoop();
    void tcpLoop();
    void keepAlive();
    void sendVoice(const uint8_t* opus, int len);
    void playFrame(int who, int seq, const uint8_t* data, int len);
    static void captureCb(void* self, Uint8* stream, int len);
    static void playCb(void* self, Uint8* stream, int len);
    void onCapture(const int16_t* s, int n);

    std::string host_;
    int udpPort_ = 0, tcpPort_ = 0;
    uint32_t token_ = 0;
    std::atomic<bool> running_{false}, talking_{false}, udpOk_{false}, tcpOk_{false};
    std::atomic<int> micLevel_{0};
    std::atomic<int64_t> udpAckAt_{0};
    int udp_ = -1;
    std::atomic<int> tcp_{-1};
    std::vector<uint8_t> udpAddr_;              // sockaddr của máy chủ
    std::thread rx_, tcpTh_, ka_;
    std::mutex mu_, peerMu_, tcpSendMu_;
    std::string err_;
    std::map<int, Peer> peers_;
    SDL_AudioDeviceID cap_ = 0, play_ = 0;
    void* enc_ = nullptr;                       // OpusEncoder*
    std::vector<int16_t> capBuf_;
    uint16_t seq_ = 0;
};

}  // namespace fba
