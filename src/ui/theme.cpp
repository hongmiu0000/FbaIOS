#include <deque>
#include "theme.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <map>

#include "imgui_internal.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#include "../../third_party/stb/stb_image.h"

#include "../app/util.h"

namespace ui {

static SDL_Renderer* g_ren = nullptr;
static std::string g_data;
static ImFont* g_big = nullptr;
static ImFont* g_small = nullptr;
static std::map<std::string, ImTextureID> g_icons;

ImU32 col(uint32_t c, int a) { return IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, a); }
ImVec4 vcol(uint32_t c, float a) { return ImVec4(((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, a); }

ImFont* fontBig() { return g_big ? g_big : ImGui::GetFont(); }
ImFont* fontSmall() { return g_small ? g_small : ImGui::GetFont(); }

static void setupStyle() {
    ImGui::StyleColorsLight();
    auto& s = ImGui::GetStyle();
    s.WindowRounding = 16; s.ChildRounding = 14; s.FrameRounding = 12; s.PopupRounding = 14; s.GrabRounding = 10;
    s.ScrollbarRounding = 10; s.TabRounding = 12;
    s.WindowPadding = ImVec2(16, 14); s.FramePadding = ImVec2(12, 7); s.ItemSpacing = ImVec2(10, 9); s.ItemInnerSpacing = ImVec2(8, 6);
    s.ScrollbarSize = 12; s.WindowBorderSize = 1; s.ChildBorderSize = 1; s.PopupBorderSize = 1; s.FrameBorderSize = 1;
    s.WindowTitleAlign = ImVec2(0.5f, 0.5f);
    auto* c = s.Colors;
    c[ImGuiCol_Text] = vcol(TEXT);
    c[ImGuiCol_TextDisabled] = vcol(SUB);
    c[ImGuiCol_WindowBg] = vcol(BG);
    c[ImGuiCol_ChildBg] = vcol(BG, 0);
    c[ImGuiCol_PopupBg] = vcol(BG);
    c[ImGuiCol_Border] = vcol(LINE);
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = vcol(SURFACE);
    c[ImGuiCol_FrameBgHovered] = vcol(0xE6F3FA);
    c[ImGuiCol_FrameBgActive] = vcol(0xDCEFF8);
    c[ImGuiCol_TitleBg] = vcol(SURFACE2);
    c[ImGuiCol_TitleBgActive] = vcol(SURFACE2);
    c[ImGuiCol_TitleBgCollapsed] = vcol(SURFACE2);
    c[ImGuiCol_MenuBarBg] = vcol(BG);
    c[ImGuiCol_ScrollbarBg] = vcol(BG, 0);
    c[ImGuiCol_ScrollbarGrab] = vcol(SEA, .55f);
    c[ImGuiCol_ScrollbarGrabHovered] = vcol(SEA, .8f);
    c[ImGuiCol_ScrollbarGrabActive] = vcol(HEAD);
    c[ImGuiCol_CheckMark] = vcol(0xE8833A);
    c[ImGuiCol_SliderGrab] = vcol(ACCENT);
    c[ImGuiCol_SliderGrabActive] = vcol(0xE8833A);
    c[ImGuiCol_Button] = vcol(SURFACE);
    c[ImGuiCol_ButtonHovered] = vcol(0xFFE3CC);
    c[ImGuiCol_ButtonActive] = vcol(ACCENT);
    c[ImGuiCol_Header] = vcol(0xFFE3CC);
    c[ImGuiCol_HeaderHovered] = vcol(0xFFD2AE);
    c[ImGuiCol_HeaderActive] = vcol(ACCENT);
    c[ImGuiCol_Separator] = vcol(LINE);
    c[ImGuiCol_Tab] = vcol(SURFACE);
    c[ImGuiCol_TabHovered] = vcol(0xFFE3CC);
    c[ImGuiCol_TabSelected] = vcol(ACCENT);
    c[ImGuiCol_TableHeaderBg] = vcol(SURFACE);
    c[ImGuiCol_TableRowBg] = vcol(BG, 0);
    c[ImGuiCol_TableRowBgAlt] = vcol(SURFACE, .6f);
    c[ImGuiCol_TableBorderLight] = vcol(LINE);
    c[ImGuiCol_TableBorderStrong] = vcol(LINE);
    c[ImGuiCol_PlotHistogram] = vcol(ACCENT);
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.17f, 0.23f, 0.28f, 0.35f);
    c[ImGuiCol_NavHighlight] = vcol(SEA);
    c[ImGuiCol_TextSelectedBg] = vcol(SEA, .35f);
}

/** Font trong data/ nằm trong exe => nạp từ bộ nhớ. */
static ImFont* addFontData(const std::string& path, float px, ImFontConfig cfg, const ImWchar* ranges) {
    static std::deque<std::string> keep;   // ImGui giữ con trỏ tới dữ liệu font
    std::string b = fba::readFile(path);
    if (b.empty()) return nullptr;
    keep.push_back(std::move(b));
    cfg.FontDataOwnedByAtlas = false;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF((void*)keep.back().data(), (int)keep.back().size(), px, &cfg, ranges);
}

static float g_density = 1.f;   // điểm ảnh thật / điểm giao diện: nét chữ vẽ đúng độ phân giải màn hình (Retina)

static void setupFonts() {
    ImGuiIO& io = ImGui::GetIO();
    std::string qb = fba::joinPath(fba::joinPath(g_data, "fonts"), "Quicksand-Bold.ttf");
    std::string q = qb;   // chữ đậm (Quicksand Bold) cho mọi cỡ: nhìn chắc chắn, rõ nét
    std::string dj = fba::joinPath(fba::joinPath(g_data, "fonts"), "DejaVuSans-Bold.ttf");
    static ImVector<ImWchar> main, sym;
    {
        ImFontGlyphRangesBuilder b;
        b.AddRanges(io.Fonts->GetGlyphRangesVietnamese());
        b.AddText("‹›·…–—•“”‘’©");
        b.BuildRanges(&main);
    }
    {
        static const ImWchar r[] = {0x2010, 0x205E, 0x2190, 0x21FF, 0x2200, 0x22FF, 0x2300, 0x23FF, 0x25A0, 0x25FF, 0x2600, 0x27BF, 0x2B00, 0x2BFF, 0xFF01, 0xFF5E, 0};
        ImFontGlyphRangesBuilder b;
        b.AddRanges(r);
        b.BuildRanges(&sym);
    }
    auto add = [&](float px, bool bold = false) -> ImFont* {
        ImFont* f = nullptr;
        ImFontConfig mc; mc.RasterizerDensity = g_density; mc.OversampleH = g_density > 1.5f ? 1 : 2; mc.OversampleV = 1;
        f = addFontData(bold ? qb : q, px, mc, main.Data);
        if (!f && bold) f = addFontData(q, px, mc, main.Data);
        if (!f) {
            const char* cands[] = {
#ifdef _WIN32
                "C:\\Windows\\Fonts\\segoeuib.ttf", "C:\\Windows\\Fonts\\arialbd.ttf", "C:\\Windows\\Fonts\\segoeui.ttf",
#else
                "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
#endif
            };
            for (auto* c : cands) if (fba::fileExists(c) && (f = io.Fonts->AddFontFromFileTTF(c, px, nullptr, main.Data))) break;
        }
        if (!f) return io.Fonts->AddFontDefault();
        {   // ký tự mũi tên / ký hiệu Quicksand không có
            ImFontConfig cfg;
            cfg.MergeMode = true; cfg.RasterizerDensity = g_density; cfg.OversampleH = g_density > 1.5f ? 1 : 2; cfg.OversampleV = 1;
            cfg.GlyphOffset = ImVec2(0, px * 0.04f);
            addFontData(dj, px * 0.92f, cfg, sym.Data);
        }
        return f;
    };
    add(18.5f);   // font chính (đầu tiên = mặc định)
    g_big = add(27.f, true);
    g_small = add(15.5f);
}

void setup(SDL_Renderer* r, const std::string& dataDir, float density) {
    g_density = std::max(1.f, std::min(3.f, density));
    g_ren = r;
    g_data = dataDir;
    setupStyle();
    setupFonts();
}

ImTextureID textureFromImage(const std::string& bytes, int* outW, int* outH) {
    if (!g_ren || bytes.empty()) return 0;
    int w, h, n;
    unsigned char* px = stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &w, &h, &n, 4);
    if (!px) return 0;
    ImTextureID id = 0;
    SDL_Texture* t = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) {
        SDL_UpdateTexture(t, nullptr, px, w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        id = (ImTextureID)(intptr_t)t;
    }
    if (outW) *outW = w;
    if (outH) *outH = h;
    stbi_image_free(px);
    return id;
}

unsigned char* decodeImage(const std::string& bytes, int* w, int* h) {
    int n;
    return stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), w, h, &n, 4);
}
void freeImage(unsigned char* p) { stbi_image_free(p); }

ImTextureID icon(const std::string& rel) {
    auto it = g_icons.find(rel);
    if (it != g_icons.end()) return it->second;
    ImTextureID id = 0;
    std::string bytes = g_ren ? fba::readFile(fba::joinPath(g_data, rel)) : std::string();
    if (!bytes.empty()) {
        int w, h, n;
        unsigned char* px = stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &w, &h, &n, 4);
        if (px) {
            SDL_Texture* t = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
            if (t) {
                SDL_UpdateTexture(t, nullptr, px, w * 4);
                SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
                id = (ImTextureID)(intptr_t)t;
            }
            stbi_image_free(px);
        }
    }
    g_icons[rel] = id;
    return id;
}

// HUD vật phẩm IGS: nạp .png theo đường dẫn tuyệt đối (cạnh app), có nhớ đệm riêng theo đường dẫn.
ImTextureID iconFile(const std::string& path) {
    auto it = g_icons.find(path);
    if (it != g_icons.end()) return it->second;
    ImTextureID id = 0;
    std::string bytes = g_ren ? fba::readFile(path) : std::string();
    if (!bytes.empty()) {
        int w, h, n;
        unsigned char* px = stbi_load_from_memory((const unsigned char*)bytes.data(), (int)bytes.size(), &w, &h, &n, 4);
        if (px) {
            SDL_Texture* t = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
            if (t) {
                SDL_UpdateTexture(t, nullptr, px, w * 4);
                SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
                id = (ImTextureID)(intptr_t)t;
            }
            stbi_image_free(px);
        }
    }
    g_icons[path] = id;
    return id;
}

void gradient(ImDrawList* dl, ImVec2 a, ImVec2 b, uint32_t c0, uint32_t c1, float rounding, ImDrawFlags flags, bool diagonal) {
    int v0 = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, IM_COL32_WHITE, rounding, flags);
    int v1 = dl->VtxBuffer.Size;
    ImVec2 p1 = diagonal ? b : ImVec2(b.x, a.y);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, v0, v1, a, p1, col(c0), col(c1));
}

void shadow(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, int strength) {
    for (int i = 3; i >= 1; --i)
        dl->AddRectFilled(ImVec2(a.x - i * .5f + 1, a.y + i), ImVec2(b.x + i * .5f - 1, b.y + i * 1.3f), IM_COL32(43, 143, 179, 9 * strength), rounding + i);
}

bool pill(const char* label, uint32_t bg, uint32_t fg, ImVec2 size, uint32_t border, ImTextureID ic) {
    ImGuiStyle& s = ImGui::GetStyle();
    const char* end = ImGui::FindRenderedTextEnd(label);
    ImVec2 ts = ImGui::CalcTextSize(label, end);
    float icw = ic ? ts.y + 6 : 0;
    if (size.x <= 0) size.x = ts.x + icw + s.FramePadding.x * 2 + 8;
    if (size.y <= 0) size.y = ts.y + s.FramePadding.y * 2 + 4;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(label, size);
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 q(p.x + size.x, p.y + size.y);
    float r = std::min(size.y * .5f, 18.f);
    bool disabled = (GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
    if (!disabled) shadow(dl, p, q, r, act ? 0 : 1);
    ImU32 b = col(bg, disabled ? 120 : 255);
    if (hov && !disabled) b = ImGui::ColorConvertFloat4ToU32(ImLerp(vcol(bg), act ? vcol(TEXT) : vcol(WHITE), act ? .10f : .22f));
    dl->AddRectFilled(p, q, b, r);
    if (border) dl->AddRect(p, q, col(border), r, 0, 1.2f);
    float x = p.x + (size.x - ts.x - icw) * .5f, y = p.y + (size.y - ts.y) * .5f;
    if (ic) { dl->AddImage(ic, ImVec2(x, y), ImVec2(x + ts.y, y + ts.y)); x += icw; }
    dl->AddText(ImVec2(x, y), col(fg, disabled ? 140 : 255), label, end);
    return clicked && !disabled;
}

bool chip(const char* label, bool on, ImVec2 size) {
    return on ? pill(label, ACCENT, ON_ACCENT, size) : pill(label, BG, TEXT, size, LINE);
}

bool tile(const char* id, ImTextureID ic, const char* label, ImVec2 size, bool on, bool disabled) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    bool clicked = ImGui::InvisibleButton("##t", size);
    ImGui::PopID();
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 q(p.x + size.x, p.y + size.y);
    shadow(dl, p, q, 16);
    uint32_t bg = on ? 0xFFE9D6 : (hov && !disabled ? 0xEAF6FC : BG);
    dl->AddRectFilled(p, q, col(bg), 16);
    dl->AddRect(p, q, col(on ? ACCENT : (hov ? SEA : LINE)), 16, 0, on ? 2.f : 1.2f);
    float isz = std::min(size.y * 0.46f, size.x * 0.5f);
    float lineH = ImGui::GetTextLineHeight();
    float top = p.y + (size.y - isz - 6 - lineH) * 0.5f;
    if (ic) {
        ImVec2 ia(p.x + (size.x - isz) * .5f, top);
        dl->AddImage(ic, ia, ImVec2(ia.x + isz, ia.y + isz), ImVec2(0, 0), ImVec2(1, 1), disabled ? IM_COL32(255, 255, 255, 110) : IM_COL32_WHITE);
    }
    ImVec2 ts = ImGui::CalcTextSize(label);
    float tx = p.x + std::max(6.f, (size.x - ts.x) * .5f);
    dl->PushClipRect(p, q, true);
    dl->AddText(ImVec2(tx, ic ? top + isz + 6 : p.y + (size.y - ts.y) * .5f), col(disabled ? SUB : TEXT), label);
    dl->PopClipRect();
    return clicked && !disabled;
}

bool headButton(const char* id, ImTextureID ic, const char* tip, float sz) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool c = ImGui::InvisibleButton(id, ImVec2(sz, sz));
    bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + sz, p.y + sz), IM_COL32(255, 255, 255, hov ? 95 : 55), sz * .5f);
    float pad = sz * 0.22f;
    if (ic) dl->AddImage(ic, ImVec2(p.x + pad, p.y + pad), ImVec2(p.x + sz - pad, p.y + sz - pad));
    if (hov && tip) ImGui::SetTooltip("%s", tip);
    return c;
}

void badge(const char* text, uint32_t bg, uint32_t fg) {
    ImGui::PushFont(fontSmall());
    ImVec2 ts = ImGui::CalcTextSize(text);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 sz(ts.x + 16, ts.y + 6);
    ImGui::Dummy(sz);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), col(bg), sz.y * .5f);
    dl->AddText(ImVec2(p.x + 8, p.y + 3), col(fg), text);
    ImGui::PopFont();
}

static ImVector<ImGuiID> g_cards;

bool beginCard(const char* id, ImVec2 size, uint32_t bg, uint32_t border, float pad) {
    ImGuiID gid = ImGui::GetID(id);
    g_cards.push_back(gid);
    // bóng vẽ trước thẻ (dùng chiều cao khung trước) để nằm dưới thẻ
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = size.x > 0 ? size.x : ImGui::GetContentRegionAvail().x + size.x;
    float h = size.y > 0 ? size.y : ImGui::GetStateStorage()->GetFloat(gid, 0.f);
    if (h > 0) shadow(ImGui::GetWindowDrawList(), p, ImVec2(p.x + w, p.y + h), 16);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, vcol(bg));
    ImGui::PushStyleColor(ImGuiCol_Border, vcol(border));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad - 2));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 16);
    ImGuiChildFlags f = ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding;
    if (size.y <= 0) f |= ImGuiChildFlags_AutoResizeY;
    return ImGui::BeginChild(id, size, f, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
}

void endCard() {
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
    ImGui::GetStateStorage()->SetFloat(g_cards.back(), ImGui::GetItemRectSize().y);
    g_cards.pop_back();
}

void cardTitle(ImTextureID ic, const char* title, const char* sub) {
    float h = ImGui::GetTextLineHeight();
    if (ic) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float s = h + 14;
        dl->AddRectFilled(p, ImVec2(p.x + s, p.y + s), col(SURFACE2), 12);
        dl->AddImage(ic, ImVec2(p.x + 4, p.y + 4), ImVec2(p.x + s - 4, p.y + s - 4));
        ImGui::Dummy(ImVec2(s, s));
        ImGui::SameLine();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 7);
    }
    ImGui::TextColored(vcol(HEAD), "%s", title);
    if (sub) {
        ImGui::PushFont(fontSmall());
        ImGui::PushStyleColor(ImGuiCol_Text, vcol(SUB));
        ImGui::TextWrapped("%s", sub);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }
    ImGui::Dummy(ImVec2(0, 2));
}

void textCol(uint32_t c, const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    ImGui::PushStyleColor(ImGuiCol_Text, vcol(c));
    ImGui::TextV(fmt, ap);
    ImGui::PopStyleColor();
    va_end(ap);
}

void subText(const char* fmt, ...) {
    va_list ap; va_start(ap, fmt);
    ImGui::PushFont(fontSmall());
    ImGui::PushStyleColor(ImGuiCol_Text, vcol(SUB));
    ImGui::TextWrappedV(fmt, ap);
    ImGui::PopStyleColor();
    ImGui::PopFont();
    va_end(ap);
}

bool input(const char* id, const char* hint, char* buf, size_t n, float w, ImGuiInputTextFlags f) {
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 18);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(16, 9));
    if (w) ImGui::SetNextItemWidth(w);
    bool r = ImGui::InputTextWithHint(id, hint, buf, n, f);
    ImGui::PopStyleVar(2);
    return r;
}

}  // namespace ui
