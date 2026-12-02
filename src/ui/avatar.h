// Ảnh đại diện (giống Avatars bên Android): "av:<uid>:<bản>" xin qua máy chủ (sảnh hoặc kết nối phòng), lưu đệm ra đĩa,
// vẽ hình tròn có viền trắng; chưa có ảnh thì vẽ chữ cái đầu trên nền màu.
#pragma once
#include <functional>
#include <string>

#include "imgui.h"

namespace ui {

void avatarInit(const std::string& cacheDir);
/** Cách xin ảnh "av:" (sảnh hoặc kết nối phòng). */
void avatarSetFetcher(std::function<void(const std::string&)> f);
/** Dữ liệu ảnh về (gọi trên luồng giao diện). bytes rỗng = không có ảnh. */
void avatarFeed(const std::string& id, const std::string& bytes);
/** Vẽ ảnh tròn đường kính size tại p. */
void avatarDraw(ImDrawList* dl, ImVec2 p, float size, const std::string& id, const std::string& name, bool ring = true);
/** Ảnh tròn như một widget. */
void avatar(const std::string& id, const std::string& name, float size, bool ring = true);
/** Mỗi khung: lấy ảnh tải từ http xong. */
void avatarPump();

/** Ảnh chọn từ máy => JPEG vuông 160 px (< 96 KB) để gửi lên máy chủ. "" = lỗi. */
std::string avatarJpegFromFile(const std::string& path, std::string& err);

}  // namespace ui
