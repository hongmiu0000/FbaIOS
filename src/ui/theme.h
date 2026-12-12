// Giao diện giống app Android (Ui.kt object C): màu pastel, font Quicksand đậm, thẻ bo góc nổi, icon từ assets Android.
#pragma once
#include <SDL.h>

#include <cstdint>
#include <string>

#include "imgui.h"

namespace ui {

// bảng màu giống hệt C bên Android
enum : uint32_t {
    BG = 0xFFFFFF, SURFACE = 0xF2F8FC, SURFACE2 = 0xE3F4F1, LINE = 0xDCE8EF,
    ACCENT = 0xFFAA6E, ON_ACCENT = 0x5A2E0E, YELLOW = 0xFFD966,
    SEA = 0x7EC8E3, TURQ = 0x6FD6C3, HEAD = 0x2B8FB3, HEAD2 = 0x3FB6C9,
    TEXT = 0x2E3A46, SUB = 0x6E7F8D, OK = 0x22A88F, WARN = 0xE8684A,
    ORANGE1 = 0xFF9A4D, ORANGE2 = 0xFFB870,
    BLUE_BG = 0xD6ECFA, BLUE_FG = 0x1F5F8B, BLUE_LINE = 0x9CCDEB,
    FOLDER_BG = 0xFFF8E8, FOLDER_LINE = 0xFFD98A, WHITE = 0xFFFFFF,
};

ImU32 col(uint32_t rgb, int a = 255);
ImVec4 vcol(uint32_t rgb, float a = 1.f);

void setup(SDL_Renderer* r, const std::string& dataDir, float density = 1.f);   // style + font (gọi trước khi backend tạo texture font)
ImFont* fontBig();     // 26 px — tiêu đề
ImFont* fontSmall();   // 15 px — chữ phụ

/** Icon PNG trong data/ (vd "ui/back.png", "menu_icons/save.png"). 0 nếu thiếu file. */
ImTextureID icon(const std::string& rel);
/** Icon PNG theo đường dẫn tuyệt đối (HUD vật phẩm IGS cạnh app). 0 nếu thiếu file. */
ImTextureID iconFile(const std::string& path);

/** Ảnh PNG/JPEG/BMP trong bộ nhớ => texture (0 nếu lỗi). */
ImTextureID textureFromImage(const std::string& bytes, int* w = nullptr, int* h = nullptr);
/** Giải nén ảnh thành RGBA (giải phóng bằng freeImage). */
unsigned char* decodeImage(const std::string& bytes, int* w, int* h);
void freeImage(unsigned char* p);

/** Hình chữ nhật bo góc tô màu chuyển (ngang hoặc chéo). */
void gradient(ImDrawList* dl, ImVec2 a, ImVec2 b, uint32_t c0, uint32_t c1, float rounding, ImDrawFlags flags = 0, bool diagonal = false);
/** Bóng mờ dưới thẻ. */
void shadow(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, int strength = 1);

/** Nút bo tròn tô màu (cam = ACCENT, xanh pastel = BLUE_BG…). size.x = 0: vừa chữ. */
bool pill(const char* label, uint32_t bg, uint32_t fg, ImVec2 size = ImVec2(0, 0), uint32_t border = 0, ImTextureID ic = 0);
inline bool orange(const char* l, ImVec2 s = ImVec2(0, 0)) { return pill(l, ACCENT, ON_ACCENT, s); }
inline bool blue(const char* l, ImVec2 s = ImVec2(0, 0)) { return pill(l, BLUE_BG, BLUE_FG, s, BLUE_LINE); }
inline bool soft(const char* l, ImVec2 s = ImVec2(0, 0)) { return pill(l, SURFACE, TEXT, s, LINE); }
inline bool danger(const char* l, ImVec2 s = ImVec2(0, 0)) { return pill(l, 0xFDE3DC, WARN, s, 0xF5B7A6); }
/** Chip chọn (bật = cam, tắt = trắng viền). */
bool chip(const char* label, bool on, ImVec2 size = ImVec2(0, 0));
/** Ô to: icon trên, chữ dưới (menu trong game, cài đặt). */
bool tile(const char* id, ImTextureID ic, const char* label, ImVec2 size, bool on = false, bool disabled = false);
/** Nút icon tròn trên thanh tiêu đề (nền trắng mờ). */
bool headButton(const char* id, ImTextureID ic, const char* tip, float size = 40);
/** Nhãn tròn nhỏ. */
void badge(const char* text, uint32_t bg, uint32_t fg);

/** Thẻ trắng bo góc có viền + bóng. h = 0: tự cao theo nội dung. */
bool beginCard(const char* id, ImVec2 size = ImVec2(0, 0), uint32_t bg = BG, uint32_t border = LINE, float pad = 14);
void endCard();
/** Tiêu đề mục trong thẻ: icon + chữ đậm màu HEAD. */
void cardTitle(ImTextureID ic, const char* title, const char* sub = nullptr);

void textCol(uint32_t c, const char* fmt, ...);
void subText(const char* fmt, ...);     // chữ phụ màu SUB, tự xuống dòng
/** Ô nhập bo tròn nền SURFACE. */
bool input(const char* id, const char* hint, char* buf, size_t n, float w, ImGuiInputTextFlags f = 0);

}  // namespace ui
