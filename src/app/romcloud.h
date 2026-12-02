// Tải ROM từ thư mục Drive (giống RomCloud bên Android): Apps Script ?action=rom&name=X.zip => id file => tải về.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fba {

class GameDb;

/** Apps Script dùng chung với app Android (Updater.CONFIG_URL). */
extern const char* CONFIG_URL;

/** Các zip cần để chạy game: chính nó + game gốc (clone) + BIOS theo phần cứng. */
std::vector<std::string> neededZips(const GameDb& db, const std::string& set);
std::vector<std::string> missingZips(const GameDb& db, const std::string& romDir, const std::string& set);

class RomFetcher {
public:
    ~RomFetcher() { cancel(); }
    /** Tải lần lượt các game (tên không đuôi). force = tải đè cả khi đã có. */
    void start(const std::string& romDir, const std::vector<std::string>& games, bool force);
    void cancel();
    /** Huỷ không chờ (bấm nút Huỷ). */
    void requestCancel() { cancel_ = true; }
    bool running() const { return running_.load(); }
    /** Vừa xong (một lần): true + ok/err. */
    bool takeResult(bool& ok, std::string& err);
    std::string current() { std::lock_guard<std::mutex> lk(mu_); return cur_; }
    uint64_t done() const { return done_.load(); }
    uint64_t total() const { return total_.load(); }
    int index() const { return idx_.load(); }
    int count() const { return cnt_.load(); }

private:
    void run(std::string dir, std::vector<std::string> games, bool force);
    std::thread th_;
    std::atomic<bool> running_{false}, cancel_{false}, finished_{false}, ok_{false};
    std::atomic<uint64_t> done_{0}, total_{0};
    std::atomic<int> idx_{0}, cnt_{0};
    std::mutex mu_;
    std::string cur_, err_;
};

}  // namespace fba
