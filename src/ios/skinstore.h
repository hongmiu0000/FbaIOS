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
    /** Thư mục đệm (danh sách + ảnh xem trước tải sẵn, giống Android files/skinstore). Gọi 1 lần lúc mở app. */
    void setCacheDir(const std::string& d);
    void refresh(const std::string& configUrl);              // tải danh sách (nền) rồi tải sẵn ảnh xem trước
    /** Ảnh xem trước đã tải về máy ("" = chưa có). */
    std::string previewPath(const std::string& name);
    /** Có ảnh xem trước mới tải về (để giao diện nạp lại ảnh). */
    int previewSerial() const { return prevSerial_.load(); }
    /** Skin đã bung mà trong thư mục vẫn còn file .zip => xoá zip (thừa, tốn chỗ). */
    static void cleanZips(const std::string& skinDir);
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
    std::atomic<int> pct_{0}, prevSerial_{0};
    std::string cache_;
    bool cacheLoaded_ = false;
    void loadCache();
    void fetchPreviews(const std::vector<RemoteSkin>& list);
    std::mutex mu_;
    std::vector<RemoteSkin> list_;
    std::string listErr_, curName_, doneName_, doneErr_;
};

}  // namespace fba
