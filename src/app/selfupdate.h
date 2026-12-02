// TỰ CẬP NHẬT bản PC (giống Android): tải zip ở ô pcZip => giải nén đè lên thư mục app => mở lại app => báo "đã cập nhật".
// File đang chạy (FbaOnline.exe, *.dll) không ghi đè được trên Windows nhưng ĐỔI TÊN được: đổi thành *.old rồi ghi file mới;
// lần mở sau xoá *.old. Không bao giờ ghi đè cài đặt / dữ liệu người dùng (fbapc.ini, roms, saves, patch...).
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace fba {
namespace SelfUpdate {

enum Phase { IDLE, DOWNLOADING, INSTALLING, READY, FAILED };

struct State {
    std::atomic<int> phase{IDLE};
    std::atomic<uint64_t> got{0}, total{0};
    std::atomic<bool> cancel{false};
    std::mutex mu;
    std::string err;
};
State& state();

/** Bắt đầu tải + cài (chạy nền). baseDir = thư mục chứa FbaOnline.exe. */
void start(const std::string& baseDir, const std::string& zipUrl, const std::string& version, const std::vector<std::string>& notes);

/** Gọi khi mở app: dọn file *.old; vừa cập nhật xong => true + phiên bản / ghi chú (chỉ trả về 1 lần). */
bool finishPending(const std::string& baseDir, std::string& version, std::vector<std::string>& notes);

/** Mở lại app (bản mới). Gọi xong thì thoát app. */
bool relaunch(const std::string& baseDir);

/** Cài từ file zip đã có (dùng cho start và để kiểm thử). "" = thành công. */
std::string installZip(const std::string& baseDir, const std::string& zipPath, const std::string& version, const std::vector<std::string>& notes);

}  // namespace SelfUpdate
}  // namespace fba
