// "Bản vá full nhân vật" cho game OpenBOR (.pak) — giống SavePatch.kt bên Android.
// Drive: file <tên game>.sav trong thư mục "FBA Online - Bản vá OpenBOR" (Apps Script ?action=sav&name=).
// Máy: lõi AnyBOR tự tạo <saves>/AnyBOR/<tên game>/<thư mục engine, vd 6330-lns-010g>/Saves/ khi chọn nhân vật.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

namespace fba {

class SavePatch {
public:
    enum State { IDLE, CHECKING, NONE, FOUND, ERROR, DOWNLOADING, DONE };
    struct Hit { std::string id, name; long long size = 0; };

    /** Hỏi máy chủ có file vá cho game này không (luồng nền). */
    void check(const std::string& game);
    /** Tải rồi chép vào thư mục Saves (all = mọi engine, không thì 1 engine). */
    void install(const std::string& savesRoot, bool all);

    State state() const { return state_.load(); }
    std::string game() const { std::lock_guard<std::mutex> l(mu_); return game_; }
    Hit hit() const { std::lock_guard<std::mutex> l(mu_); return hit_; }
    std::string message() const { std::lock_guard<std::mutex> l(mu_); return msg_; }
    float progress() const { return progress_.load(); }
    void cancel() { cancel_.store(true); }

    /** Thư mục Saves của game (mới dùng gần nhất trước); all = mọi engine, không thì engine mặc định. */
    static std::vector<std::string> targets(const std::string& savesRoot, const std::string& game, bool all);
    /** Đã vá đúng bản đang có trên máy chủ chưa. */
    static bool patched(const std::string& savesRoot, const std::string& game, const Hit& h, bool all);

private:
    std::atomic<State> state_{IDLE};
    std::atomic<float> progress_{0};
    std::atomic<bool> cancel_{false};
    mutable std::mutex mu_;
    std::string game_, msg_;
    Hit hit_;
};

}  // namespace fba
