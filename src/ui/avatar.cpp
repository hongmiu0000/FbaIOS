#include "avatar.h"

#include <SDL.h>

#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "theme.h"
#include "../app/http.h"
#include "../app/util.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "../../third_party/stb/stb_image_write.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "../../third_party/stb/stb_image_resize.h"

namespace ui {

namespace {
struct Entry { ImTextureID tex = 0; bool asked = false; double askedAt = 0; bool none = false; };
std::map<std::string, Entry> g_av;
std::string g_dir;
std::function<void(const std::string&)> g_fetch;
std::mutex g_mu;
std::vector<std::pair<std::string, std::string>> g_httpDone;

std::string fileFor(const std::string& id) {
    std::string s;
    for (char c : id) s += (isalnum((unsigned char)c) || c == '-' || c == '_') ? c : '_';
    if (s.size() > 120) s = s.substr(s.size() - 120);
    return fba::joinPath(g_dir, s + ".img");
}

uint32_t nameColor(const std::string& n) {
    static const uint32_t cols[] = {0x7EC8E3, 0xFFAA6E, 0x6FD6C3, 0xB59CE6, 0xF49AC1, 0x8FCB6B, 0xF2C14E, 0x5FA8D3};
    uint32_t h = 0;
    for (unsigned char c : n) h = h * 31 + c;
    return cols[h % 8];
}

std::string firstLetter(const std::string& n) {
    if (n.empty()) return "?";
    unsigned char c = (unsigned char)n[0];
    size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
    std::string s = n.substr(0, len);
    if (len == 1) s[0] = (char)toupper(c);
    return s;
}
}  // namespace

void avatarInit(const std::string& dir) { g_dir = dir; fba::makeDirs(dir); }
void avatarSetFetcher(std::function<void(const std::string&)> f) { g_fetch = std::move(f); }

void avatarFeed(const std::string& id, const std::string& bytes) {
    Entry& e = g_av[id];
    if (bytes.empty()) { e.none = true; return; }
    ImTextureID t = textureFromImage(bytes);
    if (!t) { e.none = true; return; }
    e.tex = t; e.none = false;
    if (!g_dir.empty()) fba::writeFile(fileFor(id), bytes);
}

void avatarPump() {
    std::vector<std::pair<std::string, std::string>> done;
    { std::lock_guard<std::mutex> lk(g_mu); done.swap(g_httpDone); }
    for (auto& d : done) avatarFeed(d.first, d.second);
}

static ImTextureID texFor(const std::string& id) {
    if (id.empty()) return 0;
    Entry& e = g_av[id];
    if (e.tex) return e.tex;
    if (e.none) return 0;
    double now = SDL_GetTicks64() / 1000.0;
    if (e.asked && now - e.askedAt < 8) return 0;   // đang chờ (hỏi lại sau 8 giây nếu chưa có)
    if (!e.asked && !g_dir.empty()) {
        std::string b = fba::readFile(fileFor(id));
        if (!b.empty()) { avatarFeed(id, b); if (e.tex) return e.tex; }
    }
    e.asked = true; e.askedAt = now;
    if (fba::startsWith(id, "av:")) { if (g_fetch) g_fetch(id); }
    else if (fba::startsWith(id, "http")) {
        std::thread([id] {
            std::string body, err;
            bool ok = fba::httpGet(id, body, err);
            std::lock_guard<std::mutex> lk(g_mu);
            g_httpDone.push_back({id, ok ? body : std::string()});
        }).detach();
    }
    return 0;
}

void avatarDraw(ImDrawList* dl, ImVec2 p, float s, const std::string& id, const std::string& name, bool ring) {
    ImVec2 c(p.x + s * .5f, p.y + s * .5f);
    float r = s * .5f;
    if (ring) dl->AddCircleFilled(c, r, IM_COL32_WHITE, 40);
    float in = ring ? std::max(1.5f, s * 0.06f) : 0;
    ImTextureID t = texFor(id);
    if (t) {
        dl->AddImageRounded(t, ImVec2(p.x + in, p.y + in), ImVec2(p.x + s - in, p.y + s - in), ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, r - in);
    } else {
        dl->AddCircleFilled(c, r - in, col(nameColor(name)), 40);
        std::string l = firstLetter(name);
        ImFont* f = s >= 40 ? fontBig() : ImGui::GetFont();
        float fs = std::min(f->FontSize, s * 0.55f);
        ImVec2 ts = f->CalcTextSizeA(fs, 1e9f, 0, l.c_str());
        dl->AddText(f, fs, ImVec2(c.x - ts.x * .5f, c.y - ts.y * .5f), IM_COL32_WHITE, l.c_str());
    }
}

void avatar(const std::string& id, const std::string& name, float size, bool ring) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(size, size));
    avatarDraw(ImGui::GetWindowDrawList(), p, size, id, name, ring);
}

std::string avatarJpegFromFile(const std::string& path, std::string& err) {
    std::string bytes = fba::readFile(path);
    if (bytes.empty()) { err = "Không đọc được file ảnh"; return ""; }
    int w, h;
    unsigned char* px = decodeImage(bytes, &w, &h);
    if (!px) { err = "File không phải ảnh PNG / JPEG / BMP"; return ""; }
    // cắt vuông giữa ảnh
    int s = std::min(w, h), x0 = (w - s) / 2, y0 = (h - s) / 2;
    std::vector<unsigned char> sq((size_t)s * s * 4);
    for (int y = 0; y < s; ++y) memcpy(&sq[(size_t)y * s * 4], px + ((size_t)(y + y0) * w + x0) * 4, (size_t)s * 4);
    freeImage(px);
    const int O = 160;
    std::vector<unsigned char> out((size_t)O * O * 4);
    stbir_resize_uint8(sq.data(), s, s, 0, out.data(), O, O, 0, 4);
    // nền trắng cho ảnh trong suốt, bỏ kênh alpha
    std::vector<unsigned char> rgb((size_t)O * O * 3);
    for (size_t i = 0; i < (size_t)O * O; ++i) {
        int a = out[i * 4 + 3];
        for (int k = 0; k < 3; ++k) rgb[i * 3 + k] = (unsigned char)((out[i * 4 + k] * a + 255 * (255 - a)) / 255);
    }
    std::string jpg;
    for (int q = 88; q >= 40; q -= 12) {
        jpg.clear();
        stbi_write_jpg_to_func([](void* ctx, void* data, int size) { ((std::string*)ctx)->append((const char*)data, size); },
                               &jpg, O, O, 3, rgb.data(), q);
        if (jpg.size() < 90 * 1024) break;
    }
    if (jpg.size() < 4) { err = "Không nén được ảnh"; return ""; }
    return jpg;
}

}  // namespace ui
