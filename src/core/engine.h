// Frontend libretro tối giản: nạp core (.so), chạy vòng lặp, quản lý option/input/save state.
// Không phụ thuộc Android để có thể kiểm thử trên Linux bằng core giả.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "libretro.h"
#include "netplay.h"

struct CoreOption {
    std::string key, desc, info, category;
    std::vector<std::pair<std::string, std::string>> values;  // value, label
    std::string defv;
    bool visible = true;
};

struct FrameInfo {
    int w = 0, h = 0;
    float aspect = 4.f / 3.f;
    unsigned rotation = 0;  // 0..3: bội số 90° ngược chiều kim đồng hồ (yêu cầu từ core)
    double fps = 60.0;
    double sampleRate = 48000.0;
};

class Engine {
public:
    static Engine& get();

    // Nạp core + game. Trả về "" nếu OK, ngược lại là thông báo lỗi (kèm log của core).
    std::string load(const std::string& corePath, const std::string& systemDir, const std::string& saveDir,
                     const std::string& romPath, const std::string& overrides /* "key=value\n..." */);
    void start();  // chạy thread giả lập
    void stop();   // dừng thread, unload game, deinit, dlclose (giải phóng engine)
    bool isLoaded() const { return handle_ != nullptr && gameLoaded_; }
    bool isRunning() const { return running_.load(); }
    bool shutdownRequested() const { return shutdownRequested_.load(); }

    void setPaused(bool p) { paused_.store(p); cmdCv_.notify_all(); }
    void setMuted(bool m) { muted_.store(m); }
    void setInput(int port, uint32_t mask) { if (port >= 0 && port < 4) pad_[port].store(mask); }
    /** Auto click: các bit trong mask được bấm/nhả luân phiên, mỗi pha `half` khung hình. */
    void setTurbo(int port, uint32_t mask, int half) {
        if (port >= 0 && port < 4) turbo_[port].store(mask);
        turboHalf_.store(half < 1 ? 1 : half);
    }
    /** Macro: mỗi phần tử = các nút giữ trong một khung hình (chạy lần lượt từ khung kế tiếp). */
    void runMacro(int port, const std::vector<uint32_t>& frames) {
        if (port < 0 || port >= 4) return;
        std::lock_guard<std::mutex> lk(macroMu_);
        macro_[port].assign(frames.begin(), frames.end());
    }

    bool reset();
    /** Vào menu cài đặt máy (giống F2 + khởi động lại trên FBNeo PC): giữ nút Test (qua "Hold Start" của lõi) rồi reset. */
    bool serviceMenu();
    bool saveSram();  // ghi SRAM (pin lưu của game NES/SNES) ra file .srm
    bool saveState(const std::string& path);
    bool loadState(const std::string& path);

    // Core options (định dạng chuỗi xem engine.cpp)
    std::string optionsToString();
    bool setOption(const std::string& key, const std::string& value);
    std::string getOption(const std::string& key);
    std::string inputDescriptors();  // mỗi dòng: port\x1fdevice\x1findex\x1fid\x1fmô tả
    int controllerPorts() const { return ctrlPorts_.load(); }  // số cổng tay cầm lõi báo, 0 = chưa biết

    // Log / thông báo
    std::string logText();
    std::string popMessages();
    std::string coreVersion() { return coreVersion_; }   // tên + phiên bản lõi vừa nạp (để so khớp khi chơi online)

    // Video
    bool withFrame(uint64_t lastSerial, const std::function<void(const uint32_t*, int, int)>& fn, uint64_t& serialOut);
    bool copyFrame(std::vector<uint32_t>& out, int& w, int& h);
    FrameInfo frameInfo();

    // Audio: lấy `frames` khung stereo int16; trả về số khung có dữ liệu thật (phần thiếu điền 0)
    size_t pullAudio(int16_t* out, size_t frames);

    uint64_t framesRun() const { return framesRun_.load(); }

    // ---- chơi online (lockstep) ----
    /** Bắt đầu chơi online từ khung 0 (hoặc chờ trạng thái nếu là người xem vào giữa chừng). */
    bool netStart(int fd, int slot, int active, int delay, bool needState, int udpPort = 0, uint32_t token = 0);
    /** Gói tin phòng/chat từ máy chủ chuyển lên app (out[0] = kiểu). */
    bool netPoll(std::vector<uint8_t>& out);
    /** Gửi gói tin (chat…) lên máy chủ qua kết nối đang chơi. */
    void netSend(int type, const std::vector<uint8_t>& data);
    /** Chủ phòng: đổi cheat / DIP cho cả phòng (mỗi dòng key=value, "@reset=1" = khởi động lại). */
    void netOptions(const std::string& text);
    void netStop();

    // ---- xem lại trận (phím từng khung lấy từ file thay vì mạng) ----
    /** Nạp trạng thái đầu trận, chạy lại phím pads (4 số / khung, từ khung startFrame) + các lần đổi DIP. */
    bool replayStart(const std::vector<uint8_t>& state, uint32_t startFrame, std::vector<uint32_t>&& pads,
                     std::map<uint32_t, std::string>&& opts);
    void replayStop();
    void replaySpeed(int s) { replaySpeed_.store(s < 1 ? 1 : (s > 8 ? 8 : s)); }
    /** Tăng tốc game khi chơi một mình (1..8, giống Android 2.0.7). Online / xem lại trận: bỏ qua (luôn 1 / theo replaySpeed). */
    void gameSpeed(int s) { gameSpeed_.store(s < 1 ? 1 : (s > 8 ? 8 : s)); }
    int gameSpeed() const { return gameSpeed_.load(); }
    /** "<khung đã chạy>:<tổng khung>:<xong 0/1>" */
    std::string replayStatus();
    /** Xuất video: chạy 1 khung (vòng lặp phải đang tạm dừng), trả ảnh I420 W×H + âm thanh.
     *  Trả số khung âm thanh (stereo) đã ghi vào audio, -1 = hết trận. */
    int replayExportFrame(uint8_t* yuv, int W, int H, int16_t* audio, int maxAudio);
    /** "off" | "wait-state" | "play:<slot>:<stalls>:<leftMask>:<closed>" */
    std::string netStatus();

    // ---- HUD trợ lý game IGW / IGS (đọc RAM nhẹ mỗi khung hình) — giống engine Android ----
    static constexpr int kHudSize = 128;
    void setIgsHudProfile(int profile);
    bool readIgsHud(int32_t* out, int len);

private:
    std::string coreVersion_;
    Engine() = default;

    static bool envCb(unsigned cmd, void* data);
    static void videoCb(const void* data, unsigned w, unsigned h, size_t pitch);
    static void audioCb(int16_t l, int16_t r);
    static size_t audioBatchCb(const int16_t* data, size_t frames);
    static void inputPollCb();
    static int16_t inputStateCb(unsigned port, unsigned device, unsigned index, unsigned id);
    static void logCb(enum retro_log_level level, const char* fmt, ...);
    static int64_t nowMs();

    bool env(unsigned cmd, void* data);
    void onVideo(const void* data, unsigned w, unsigned h, size_t pitch);
    void onAudio(const int16_t* data, size_t frames);
    size_t audioFill() const;
    void addLog(const std::string& s);
    std::string errorSummary(const std::string& head);
    void applyAvInfo(const retro_system_av_info& a);

    void resetDefinitions();
    void defineOptionsV2(const retro_core_options_v2* o);
    void defineOptionsV1(const retro_core_option_definition* d);
    void defineVariables(const retro_variable* v);
    void upsertOption(CoreOption&& o);
    const char* currentValueLocked(const std::string& key);

    void runLoop();
    void drainCommands();
    bool runOnLoop(std::function<bool()> fn);
    void teardown();
    bool resolveSymbols();

    // ---- core ----
    void* handle_ = nullptr;
    bool gameLoaded_ = false;
    bool inited_ = false;
    void (*r_set_env_)(retro_environment_t) = nullptr;
    void (*r_set_video_)(retro_video_refresh_t) = nullptr;
    void (*r_set_audio_)(retro_audio_sample_t) = nullptr;
    void (*r_set_audio_batch_)(retro_audio_sample_batch_t) = nullptr;
    void (*r_set_input_poll_)(retro_input_poll_t) = nullptr;
    void (*r_set_input_state_)(retro_input_state_t) = nullptr;
    void (*r_init_)() = nullptr;
    void (*r_deinit_)() = nullptr;
    void (*r_get_sysinfo_)(retro_system_info*) = nullptr;
    void (*r_get_avinfo_)(retro_system_av_info*) = nullptr;
    void (*r_set_port_dev_)(unsigned, unsigned) = nullptr;
    void (*r_reset_)() = nullptr;
    void (*r_run_)() = nullptr;
    size_t (*r_ser_size_)() = nullptr;
    bool (*r_serialize_)(void*, size_t) = nullptr;
    bool (*r_unserialize_)(const void*, size_t) = nullptr;
    bool (*r_load_game_)(const retro_game_info*) = nullptr;
    void (*r_unload_game_)() = nullptr;
    void* (*r_mem_data_)(unsigned) = nullptr;   // tuỳ chọn
    size_t (*r_mem_size_)(unsigned) = nullptr;  // tuỳ chọn
    std::string sramPath_;
    void loadSramFile();
    bool writeSramFile();

    std::string systemDir_, saveDir_, corePath_;  // core giữ con trỏ c_str()

    // ---- options ----
    std::mutex optMu_;
    std::vector<std::string> optOrder_;
    std::map<std::string, CoreOption> opts_;
    std::map<std::string, std::string> values_;     // giá trị hiện tại (giữ qua các lần core khai báo lại)
    std::map<std::string, std::string> overrides_;  // giá trị ban đầu do app truyền vào
    std::map<std::string, std::string> retBuf_;     // chuỗi trả cho core qua GET_VARIABLE
    std::vector<std::string> descs_;
    std::atomic<bool> varUpdated_{false};
    retro_core_options_update_display_callback updateDisplay_{nullptr};

    // ---- video ----
    std::mutex vidMu_;
    std::vector<uint32_t> front_, back_;
    int fw_ = 0, fh_ = 0;
    uint64_t serial_ = 0;
    unsigned pixFmt_ = RETRO_PIXEL_FORMAT_0RGB1555;
    std::mutex infoMu_;
    FrameInfo info_;

    // ---- audio: ring buffer 1 ghi / 1 đọc, đơn vị = khung stereo ----
    static constexpr size_t kRing = 1 << 15;
    std::vector<int16_t> ring_ = std::vector<int16_t>(kRing * 2, 0);
    std::atomic<size_t> rHead_{0}, rTail_{0};
    std::atomic<int64_t> lastPullMs_{0};

    // ---- input ----
    std::atomic<uint32_t> pad_[4] = {{0}, {0}, {0}, {0}};
    // ---- online ----
    std::unique_ptr<Netplay> net_;      // chỉ tạo/huỷ trên luồng giả lập (giữ netMu_ khi đổi)
    std::mutex netMu_;
    std::atomic<bool> netOn_{false};
    uint32_t netPad_[4] = {0, 0, 0, 0};
    uint8_t pmap_[4] = {0, 1, 2, 3};   // online: kênh mạng -> PL (đổi vị trí giữa trận)
    // phím thực dùng cho khung sắp chạy (đã tính auto click + macro), chỉ luồng giả lập đọc/ghi
    uint32_t eff_[4] = {0, 0, 0, 0};
    uint32_t turboCount_[4] = {0, 0, 0, 0};
    std::atomic<uint32_t> turbo_[4] = {{0}, {0}, {0}, {0}};
    std::atomic<int> turboHalf_{1};
    std::mutex macroMu_;
    std::deque<uint32_t> macro_[4];
    void computeInput();
    void advanceInput();
    uint32_t netFrame_ = 0;
    bool netStep();                     // true = đã có phím, chạy khung được
    void applyNetOptions(const std::string& text, bool allowReset);
    // ---- xem lại trận ----
    std::atomic<bool> replayOn_{false}, replayDone_{false};
    // ---- HUD IGS ----
    std::atomic<int> hudProfile_{0};
    std::mutex hudMu_;
    int32_t hudBuf_[kHudSize] = {};
    int32_t hudPendingDmg_[16] = {};
    int32_t hudPrevHp_[16] = {};
    int32_t hudMaxHp_[16] = {};
    uint32_t hudPrevUid_[16] = {};
    uint32_t hudSeq_ = 0;
    void updateIgsHud();
    void resetIgsHud();

    std::atomic<int> service_{0};   // >0: đang giữ nút Test (đếm khung)
    std::atomic<int> replaySpeed_{1};
    std::atomic<int> gameSpeed_{1};
    /** Hệ số tốc độ đang áp dụng: xem lại dùng replaySpeed_, online luôn 1, còn lại theo gameSpeed_. */
    int effSpeed() const {
        if (replayOn_.load(std::memory_order_relaxed)) return replaySpeed_.load(std::memory_order_relaxed);
        if (netOn_.load(std::memory_order_relaxed)) return 1;
        return gameSpeed_.load(std::memory_order_relaxed);
    }
    std::vector<uint32_t> repPads_;
    std::map<uint32_t, std::string> repOpts_;
    std::atomic<uint32_t> repPos_{0};
    uint32_t repTotal_ = 0;
    bool replayStep();                  // đặt phím cho khung sắp chạy; false = hết trận

    // ---- log ----
    std::mutex logMu_;
    std::deque<std::string> log_;
    std::deque<std::string> msgs_;

    // ---- thread ----
    std::thread th_;
    std::atomic<bool> running_{false};
    std::atomic<bool> paused_{false};
    std::atomic<bool> muted_{false};
    std::atomic<bool> shutdownRequested_{false};
    std::atomic<uint64_t> framesRun_{0};
    std::atomic<int> ctrlPorts_{0};
    std::mutex cmdMu_;
    std::condition_variable cmdCv_;
    std::deque<std::pair<std::function<bool()>, std::shared_ptr<std::pair<bool, bool>>>> cmds_;
    std::mutex doneMu_;
    std::condition_variable doneCv_;
};
