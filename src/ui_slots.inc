// ---------------------------------------------------------------- ô lưu trạng thái (giống Android: 8 ô, ảnh chụp + giờ lưu)
// File: <thư mục app>/states/<game>.sN.state + <game>.sN.png. Bản cũ (1 ô: saves/<game>.state) tự chuyển sang ô 1.
// Dùng chung bản PC và iOS (include trong main.cpp).
#include <ctime>
#include <map>

#ifndef STBI_WRITE_NO_STDIO
#define STBI_WRITE_NO_STDIO   // bản cài đặt ở ui/avatar.cpp không có hàm ghi file
#endif
#include "../third_party/stb/stb_image_write.h"

static const int STATE_SLOTS = 8;
static int g_slotMode = 0;                                                   // 1 = lưu, 2 = nạp (mở bảng ở khung kế tiếp)
static bool g_slotOpen = false;
static std::map<std::string, std::pair<long long, ImTextureID>> g_slotTex;   // ảnh xem trước đã nạp (theo giờ sửa file)

static std::string stateDir() { return joinPath(A.base, "states"); }
static std::string slotFile(int n) { return joinPath(stateDir(), A.game.set() + ".s" + std::to_string(n) + ".state"); }
static std::string slotThumb(int n) { return joinPath(stateDir(), A.game.set() + ".s" + std::to_string(n) + ".png"); }

static void slotTexClear() {
    for (auto& kv : g_slotTex) if (kv.second.second) SDL_DestroyTexture((SDL_Texture*)(intptr_t)kv.second.second);
    g_slotTex.clear();
}

static ImTextureID slotTexture(const std::string& path) {
    long long t = fileMtime(path);
    auto it = g_slotTex.find(path);
    if (it != g_slotTex.end() && it->second.first == t) return it->second.second;
    if (it != g_slotTex.end() && it->second.second) SDL_DestroyTexture((SDL_Texture*)(intptr_t)it->second.second);
    ImTextureID id = t > 0 ? ui::textureFromImage(readFile(path)) : 0;
    g_slotTex[path] = {t, id};
    return id;
}

/** Ảnh nhỏ của khung hình đang chơi (rộng tối đa 320) => .png cạnh file trạng thái. */
static void slotSaveThumb(int n) {
    std::vector<uint32_t> px;
    int w = 0, h = 0;
    if (!Engine::get().copyFrame(px, w, h) || w <= 0 || h <= 0 || (int)px.size() < w * h) return;
    int ow = std::min(w, 320), oh = std::max(1, h * ow / w);
    std::vector<unsigned char> rgb((size_t)ow * oh * 3);
    for (int y = 0; y < oh; ++y)
        for (int x = 0; x < ow; ++x) {
            uint32_t p = px[(size_t)(y * h / oh) * w + (x * w / ow)];
            unsigned char* o = &rgb[((size_t)y * ow + x) * 3];
            o[0] = (p >> 16) & 255; o[1] = (p >> 8) & 255; o[2] = p & 255;
        }
    std::string out;
    stbi_write_png_to_func([](void* ctx, void* data, int size) { ((std::string*)ctx)->append((const char*)data, (size_t)size); },
                           &out, ow, oh, 3, rgb.data(), ow * 3);
    if (!out.empty()) writeFile(slotThumb(n), out);
}

static void openSlots(bool save) {
    if (!A.game.loaded()) return;
    makeDirs(stateDir());
    std::string old = joinPath(A.paths.saves, A.game.set() + ".state");   // bản lưu nhanh cũ => ô 1
    if (fileExists(old) && !fileExists(slotFile(1))) renamePath(old, slotFile(1));
    g_slotMode = save ? 1 : 2;
}

static std::string slotTime(long long t) {
    time_t tt = (time_t)t;
    struct tm lt{};
#ifdef _WIN32
    localtime_s(&lt, &tt);
#else
    localtime_r(&tt, &lt);
#endif
    char b[32];
    strftime(b, sizeof b, "%d/%m/%Y %H:%M", &lt);
    return b;
}

static void uiSlots() {
    if (g_slotMode && !g_slotOpen) { ImGui::OpenPopup("##slots"); g_slotOpen = true; }
    if (!g_slotOpen) return;
    const bool save = g_slotMode == 1;
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * .5f, io.DisplaySize.y * .5f), ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(820.f, io.DisplaySize.x - 40), 0));
    if (!ImGui::BeginPopupModal("##slots", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        g_slotOpen = false; g_slotMode = 0; slotTexClear();
        return;
    }
    ImGui::PushFont(ui::fontBig());
    ui::textCol(ui::HEAD, save ? "Lưu game vào ô" : "Tải bản lưu");
    ImGui::PopFont();
    ui::subText(save ? "Chạm một ô để lưu (ô đã có sẽ bị ghi đè)." : "Chạm một ô đã lưu để chơi tiếp từ đó.");
    ImGui::Dummy(ImVec2(0, 4));
    const int cols = 4;
    const float gap = 12;
    float cw = (ImGui::GetContentRegionAvail().x - gap * (cols - 1)) / cols;
    float th = cw * 0.62f, ch = th + 52;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    int picked = 0;
    for (int n = 1; n <= STATE_SLOTS; ++n) {
        if ((n - 1) % cols) ImGui::SameLine(0, gap);
        ImGui::PushID(n);
        ImVec2 p = ImGui::GetCursorScreenPos(), e(p.x + cw, p.y + ch);
        bool click = ImGui::InvisibleButton("##slot", ImVec2(cw, ch));
        bool hov = ImGui::IsItemHovered();
        std::string f = slotFile(n);
        long long t = fileMtime(f);
        bool has = t > 0 && fileExists(f);
        dl->AddRectFilled(p, e, ui::col(hov ? 0xF7FBFE : ui::BG), 12);
        dl->AddRect(p, e, ui::col(hov ? ui::SEA : ui::LINE), 12, 0, hov ? 1.6f : 1.1f);
        ImVec2 a(p.x + 8, p.y + 8), b(e.x - 8, p.y + 8 + th);
        dl->AddRectFilled(a, b, ui::col(ui::SURFACE2), 8);
        ImTextureID tex = has ? slotTexture(slotThumb(n)) : 0;
        if (tex) {
            int tw = 0, tq = 0;
            SDL_QueryTexture((SDL_Texture*)(intptr_t)tex, nullptr, nullptr, &tw, &tq);
            float bw = b.x - a.x, bh = b.y - a.y, s = std::min(bw / std::max(1, tw), bh / std::max(1, tq));
            ImVec2 o(a.x + (bw - tw * s) * .5f, a.y + (bh - tq * s) * .5f);
            dl->AddImage(tex, o, ImVec2(o.x + tw * s, o.y + tq * s));
        } else {
            const char* em = has ? "(không có ảnh)" : "trống";
            ImVec2 ts = ImGui::CalcTextSize(em);
            dl->AddText(ImVec2((a.x + b.x - ts.x) * .5f, (a.y + b.y - ts.y) * .5f), ui::col(ui::SUB), em);
        }
        std::string title = "Ô " + std::to_string(n);
        dl->AddText(ImVec2(p.x + 10, b.y + 6), ui::col(has ? ui::TEXT : ui::SUB), title.c_str());
        ImGui::PushFont(ui::fontSmall());
        std::string sub = has ? slotTime(t) : "(trống)";
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 10, b.y + 27), ui::col(ui::SUB), sub.c_str());
        ImGui::PopFont();
        if (click) {
            if (!save && !has) toast("Ô " + std::to_string(n) + " đang trống");
            else picked = n;
        }
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(0, 6));
    float bw = 140;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw);
    bool cancel = ui::soft("Huỷ", ImVec2(bw, 40));
    if (picked) {
        auto& eng = Engine::get();
        std::string ns = std::to_string(picked);
        if (save) {
            bool ok = eng.saveState(slotFile(picked));
            if (ok) slotSaveThumb(picked);
            toast(ok ? "Đã lưu vào ô " + ns : "Lưu thất bại (game không hỗ trợ?)");
        } else {
            bool ok = eng.loadState(slotFile(picked));
            toast(ok ? "Đã tải ô " + ns : "Tải thất bại: bản lưu không khớp game / phiên bản lõi");
        }
        A.menuOpen = false;
    }
    if (picked || cancel) { ImGui::CloseCurrentPopup(); g_slotOpen = false; g_slotMode = 0; slotTexClear(); }
    ImGui::EndPopup();
}
