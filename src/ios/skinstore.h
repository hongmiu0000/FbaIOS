// Skin phím ảo tải từ máy chủ (cùng Apps Script với Android: ?action=skins, ?action=skin&name=…).
// Có bản nén (zip) => tải 1 file rồi bung; không có => tải từng ảnh. Lưu vào <Documents>/skins/<tên>/ (qua thư mục tạm .<tên>.part).
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fba {

struct RemoteSkin { std::string name, zip, preview; long long size = 0, t = 0; int count = 0; };

class SkinStore {
public:
    ~SkinStore();
    void refresh(const std::string& configUrl);              // tải danh sách (nền)
    bool loading() const { return listing_.load(); }
    std::vector<RemoteSkin> list();
    std::string listError();
    /** Tải 1 skin (nền). Một lúc chỉ 1 skin. */
    void download(const std::string& configUrl, const std::string& skinsDir, const RemoteSkin& s);
    bool busy() const { return dl_.load(); }
    std::string busyName();
    int percent() const { return pct_.load(); }
    /** Vừa tải xong (1 lần): tên skin + lỗi ("" = được). */
    bool takeDone(std::string& name, std::string& err);
    /** Thời điểm bản đã tải (file .server) — để biết máy chủ có bản mới. */
    static long long localStamp(const std::string& skinsDir, const std::string& name);

private:
    std::thread lt_, dt_;
    std::atomic<bool> listing_{false}, dl_{false}, done_{false};
    std::atomic<int> pct_{0};
    std::mutex mu_;
    std::vector<RemoteSkin> list_;
    std::string listErr_, curName_, doneName_, doneErr_;
};

}  // namespace fba
