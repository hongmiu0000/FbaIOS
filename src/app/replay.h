// Xem lại trận (giống Replay.kt + ReplayCloud.kt): danh sách trận trên Drive (Apps Script ?action=replays),
// tải file .fbr, giải mã (AES-CTR + deflate) => trạng thái đầu trận + phím từng khung + các lần đổi DIP.
#pragma once
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fba {

struct ReplayPlayer { int slot = 0; std::string name, uid, avatar; };

struct ReplayData {
    std::string game, title, dat, fingerprint;
    long long date = 0, ms = 0;
    uint32_t startFrame = 0;
    std::vector<uint8_t> state;
    std::vector<uint32_t> pads;                  // 4 số / khung
    std::map<uint32_t, std::string> opts;        // khung -> DIP / cheat
    std::vector<ReplayPlayer> players;
    int frames() const { return (int)(pads.size() / 4); }
    std::string versus() const;
};

/** Đọc file .fbr. false + err nếu hỏng. */
bool replayParse(const std::string& raw, ReplayData& out, std::string& err);

struct ReplayItem {
    std::string id, game, title;
    long long date = 0, ms = 0, size = 0;
    int frames = 0;
    std::vector<ReplayPlayer> players;
    long long seconds() const { return frames > 0 ? frames / 60 : ms / 1000; }
};

/** "1:05" / "1:02:03" */
std::string replayClock(long long seconds);
/** Ngày giờ "19/11 21:30" từ mili giây. */
std::string replayDate(long long ms);

/** Danh sách trận + tải file trận chạy nền. */
class ReplayCloud {
public:
    ~ReplayCloud();
    void list(const std::string& q, const std::string& uid, int from);
    bool loading() const { return loading_.load(); }
    /** Danh sách đang có (append khi from > 0). */
    std::vector<ReplayItem> items() { std::lock_guard<std::mutex> lk(mu_); return items_; }
    int total() { std::lock_guard<std::mutex> lk(mu_); return total_; }
    std::string error() { std::lock_guard<std::mutex> lk(mu_); return err_; }
    bool loadedOnce() const { return loadedOnce_.load(); }

    /** Tải file trận về thư mục dir (đã có thì dùng lại). Xong: takeFetched(). */
    void fetch(const std::string& dir, const ReplayItem& it);
    bool fetching() const { return fetching_.load(); }
    bool takeFetched(std::string& path, std::string& err);

private:
    std::thread th_, fth_;
    std::atomic<bool> loading_{false}, fetching_{false}, fetchedReady_{false}, loadedOnce_{false};
    std::mutex mu_;
    std::vector<ReplayItem> items_;
    int total_ = 0;
    std::string err_, fetchedPath_, fetchErr_;
};

/** Game đối kháng (data/fighting.txt): chỉ các game này được máy chủ ghi trận. */
bool isFightingGame(const std::string& dataDir, const std::string& set, const std::string& parent);

}  // namespace fba
