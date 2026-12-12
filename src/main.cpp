// FBA Online PC — giao diện SDL2 + Dear ImGui. Chơi offline và online chung phòng với bản Android.
#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "app/aiscale.h"
#include "app/game.h"
#include "app/gamedb.h"
#include "app/keys.h"
#include "app/romcloud.h"
#include <functional>
#ifdef FBA_IOS
#include <unistd.h>
#include <climits>
#include <cstdlib>
#endif
#include "app/lobby.h"
#include "app/room.h"
#include "app/util.h"
#include "core/engine.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#include "ui/theme.h"
#include "ui/avatar.h"
#include "app/voice.h"
#include "app/replay.h"
#include "app/mp4export.h"
#include "app/patches.h"
#include "app/savepatch.h"
#include "app/selfupdate.h"
#include "app/romdata.h"
#include "app/rommatch.h"
#include "app/igshud.h"
#include "app/fbao.h"
#include "app/http.h"
#include "app/json.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <csignal>
#include <ctime>
#include <set>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <commdlg.h>
#include <shellapi.h>
#include <knownfolders.h>
std::wstring plat_widen(const std::string& s);   // core/plat.cpp
#endif

#ifdef FBA_IOS
#include "ios/touchpad.h"
#include "ios/skinstore.h"
namespace fba {
void iosOpenUrl(const std::string& url); void iosKeepAwake(bool on);
void iosSafeInsets(float& top, float& left, float& bottom, float& right);
void iosSetOrientation(int mode);   // 0 tự xoay, 1 ngang, 2 dọc
}
#endif

using namespace fba;

#ifdef FBA_IOS
static const char* APP_VERSION = "1.0.0";   // bản iOS đánh số riêng
static const char* APP_NAME = "iFba Online";      // tên hiển thị của bản iOS
#else
static const char* APP_VERSION = "1.0.2";
#endif
static const char* CHEAT_TAG = "//@cheats:";

// ---------------------------------------------------------------- trạng thái app
struct App {
    Config cfg;
    GameDb db;
    std::vector<RomEntry> roms;
    std::vector<std::string> folders;   // thư mục con của roms (bản iPhone)
    Game game;
    Lobby lobby;
    RoomConn room;
    Game::Paths paths;
    std::string base;   // thư mục app

    enum Screen { LIBRARY, ONLINE, SETTINGS, PLAYING } screen = LIBRARY, back = LIBRARY;
    bool menuOpen = false, showDip = false, showCheat = false;
    std::string toast;
    double toastUntil = 0;
    std::string modalMsg;   // thông báo lỗi lớn

    // đăng nhập
    char user[64] = "", pass[64] = "", display[64] = "", server[128] = "";
    bool registerMode = false;
    // online
    enum Pending { NONE, JOIN_INFO, JOIN_CONNECT, CREATE_CONNECT } pending = NONE;
    std::string pendingCode;
    bool pendingWatch = false;
    char joinPass[64] = "";
    std::string pendingDat;
    char chatBuf[300] = "";
    char search[64] = "";
    // phím
    int keys[4][B_COUNT] = {};   // phím người chơi 1..4 (giống Android KeyMapUi): mã < 1000 = phím bàn phím, 1000 + n = nút tay cầm n
    int comboKeys[COMBO_SLOTS] = {};
    int macroKeys[MACRO_MAX] = {};
    int waitKey = -1;            // 0..: nút thường, 100+i: phím gộp i, 200+i: phím macro i
    std::vector<uint32_t> combos;     // phím gộp đang dùng (theo game)
    std::vector<Macro> macros;        // macro đang dùng (theo game)
    // tải ROM
    RomFetcher fetch;
    std::function<void()> afterFetch;
    std::string retriedCode;     // đã thử tải đè ROM cho phòng này
    std::string lastJoinGame;
    // menu trong game
    bool showCombo = false, showMacro = false;
    bool comboScopeGame = false;
    std::vector<uint32_t> comboOrig;   // bộ phím gộp lúc mở bảng (nút Hoàn tác)
    std::vector<uint32_t> comboEdit;
    std::string macroProj;       // "" = danh sách dự án
    int macroEditIdx = -2;       // -2 = không sửa, -1 = macro mới
    char macroName[16] = "";
    std::vector<MacroStep> macroSteps;
    uint32_t stepDir = 0, stepFire = 0;
    int stepFrames = 3;
    bool newProject = false, newProjectAll = false;
    char newProjectName[96] = "";

    SDL_Texture* tex = nullptr;
    int texW = 0, texH = 0;
    uint64_t frameSerial = 0;
    SDL_AudioDeviceID audio = 0;
    int smooth = 1;              // làm mịn hình game: 1 Mượt (bilinear), 3 AI nhẹ (giống app Android; bản cũ 0 = tắt => Mượt)
    std::vector<uint32_t> frameCopy, aiBuf;   // AI nhẹ: chép khung rồi phóng x2 ngoài khoá của lõi
    int aspectMode = 0;          // tỉ lệ khung hình: 0 gốc, 1 4:3, 2 16:9, 3 full (căng hết cửa sổ)
    bool hudHp = true, hudDmg = true, hudItem = true;   // HUD trợ lý IGS: máu địch · sát thương · vật phẩm (chỉ game IGS)
    // voice chat
    VoiceChat voice;
    bool voiceOn = true;
    int voiceVolume = 100;
    int voiceKey = 0;
    // xem lại trận
    ReplayCloud cloud;
    bool replayOn = false, repPaused = false, repExport = false;
    int repSpeed = 1;
    std::vector<ReplayPlayer> repPlayers;
    // auto click
    int turboMode = 0, turboSpeed = 80, turboKey = 0;
    uint32_t turboButtons = 0;
    bool turboOn = false;
    Patches patches;
    // tạo phòng xong thì mời người này
    std::string pendingInvite;
    int volume = 100;            // âm lượng 0..100
    std::vector<SDL_GameController*> pads;
};
static App A;
#ifdef FBA_IOS
static void clearRootLinks();
static void ensureRootLinks(const RomEntry& r);
static void ensureRootLinksFor(const std::string& game);
#endif
static bool romOwned(const std::string& game);

/** Đặt cỡ cửa sổ / hộp thoại kế tiếp, không vượt màn hình (iPhone dọc chỉ rộng ~430 điểm). */
static void fitWindowSize(const ImVec2& sz, ImGuiCond cond = 0) {
    ImVec2 v = ImGui::GetIO().DisplaySize, s = sz;
    if (s.x > v.x - 16) s.x = v.x - 16;
    if (s.y > v.y - 16) s.y = v.y - 16;
    ImGui::SetNextWindowSize(s, cond);
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(v.x - 16, v.y - 16));
}

#ifdef FBA_IOS
// ---------------------------------------------------------------- iOS: phím ảo cảm ứng + màn hình ảo
static TouchPad g_pad;
static SkinStore g_skins;
static SavePatch g_savPatch;          // bản vá full nhân vật OpenBOR
/** Khoá lưu vị trí phím ảo: OpenBOR riêng, game khác theo số nút bắn. */
static std::string padLayoutKey() {
    int fire = A.game.fireCount() > 0 ? A.game.fireCount() : 4;
    if (A.game.consoleSys() == SYS_NES) return "pad_layout_nes";
    if (A.game.consoleSys() == SYS_SNES) return "pad_layout_snes";
    if (A.game.consoleSys() == SYS_PS1) return "pad_layout_ps1";
    return A.game.pak() ? std::string("pad_layout_ob") : "pad_layout_f" + std::to_string(std::min(6, fire));
}
/** Bố cục phím ảo lưu riêng khi màn hình dọc. */
static std::string padLayoutKeyFor(bool port) {
    std::string k = padLayoutKey();
    return port ? k + "_port" : k;
}
/** Khoá bố cục phím ảo RIÊNG của game đang chơi (có thì game dùng bộ riêng, "lưu cho tất cả game" không đè lên). */
static std::string padOwnKey(bool port) { return "game@" + A.game.set() + "_" + padLayoutKeyFor(port); }
static bool padLayoutIsOwn(bool port) { return !A.game.set().empty() && !A.cfg.get(padOwnKey(port)).empty(); }
/** Bố cục đang có hiệu lực: bộ riêng của game nếu có, không thì bộ chung. */
static std::string padLayoutRead(bool port) { return A.cfg.get(padLayoutIsOwn(port) ? padOwnKey(port) : padLayoutKeyFor(port)); }
static bool g_padDirty = true;          // cần sắp xếp lại phím (vào game / xoay / đổi cỡ)
/** Hướng màn hình khi chơi (giống Android Prefs.orientation): 0 tự xoay, 1 ngang (mặc định), 2 dọc. Ngoài game luôn dọc. */
static int g_gameOrient = 1;
static float g_topInset = 0;            // vùng tai thỏ phía trên khi dọc (điểm giao diện ảo)
static float g_videoBottomPx = 0;       // đáy hình game (điểm ảnh thật) khi dọc — phím ảo xếp bên dưới
static void applyOrientation() {
    int mode = A.screen == App::PLAYING ? g_gameOrient : 2;
    SDL_SetHint(SDL_HINT_ORIENTATIONS, mode == 1 ? "LandscapeLeft LandscapeRight" : mode == 2 ? "Portrait" : "LandscapeLeft LandscapeRight Portrait");
    iosSetOrientation(mode);
}
static float g_padAlpha = 0.75f, g_padSize = 1.0f;
static bool g_padHideWithController = true;
static std::string g_padSkin = "skin_fbaonline";
static SDL_Renderer* g_ren = nullptr;
static float g_uiScale = 1.f;           // điểm màn hình / điểm giao diện ảo (giao diện thiết kế cho cửa sổ ~1280 x 600)
/** Màn hình đang dọc (giao diện 1 cột kiểu điện thoại). */
static bool portrait() { ImVec2 v = ImGui::GetIO().DisplaySize; return v.y > v.x; }
/** Ngang: màn hình ảo cao 560 điểm (như cửa sổ PC). Dọc: màn hình ảo rộng ~430 điểm (giao diện kiểu điện thoại). */
static float uiScaleFor(int ww, int wh) {
    if (wh > ww) return std::max(0.6f, std::min(1.25f, ww / 430.f));
    return std::max(0.45f, std::min(1.25f, wh / 560.f));
}
static bool g_mouseSwallow = false;
static ImVec4 g_editPanel(0, 0, 0, 0);   // vùng bảng chỉnh phím (toạ độ giao diện ảo): chạm vào đó không kéo nút bên dưới     // ngón tay đang bấm phím ảo => bỏ chuột giả lập của ngón đó
/** Thư mục skin: Documents/skins/<tên> (tải về) -> skin đi kèm app -> skin mặc định. */
static std::vector<std::string> padSkinDirs() {
    std::string data = joinPath(A.base, "data");
    return {joinPath(joinPath(A.base, "skins"), g_padSkin), joinPath(joinPath(data, "skins"), g_padSkin), joinPath(joinPath(data, "skins"), "default")};
}
static std::vector<std::string> padSkinList() {
    std::vector<std::string> out{"default", "skin_fbaonline"};
    static std::set<std::string> cleaned;   // skin đã bung mà còn file .zip trong thư mục => xoá (mỗi thư mục 1 lần / lần mở app)
    for (auto& n : listDir(joinPath(A.base, "skins"))) {
        std::string d = joinPath(joinPath(A.base, "skins"), n);
        if (n.empty() || n[0] == '.' || !isDir(d)) continue;
        if (cleaned.insert(n).second) SkinStore::cleanZips(d);
        if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    }
    return out;
}
/** Ảnh xem trước của skin trên máy: preview.png trong thư mục skin (tải về hoặc đi kèm app). */
static std::string localSkinPreview(const std::string& name) {
    std::string a = joinPath(joinPath(joinPath(A.base, "skins"), name), "preview.png");
    if (fileSize(a) > 0) return a;
    return joinPath(joinPath(joinPath(joinPath(A.base, "data"), "skins"), name), "preview.png");
}
/** Texture ảnh xem trước (nhớ theo đường dẫn + giờ sửa / số lần tải ảnh mới). */
static ImTextureID skinPreviewTex(const std::string& path, int* w = nullptr, int* h = nullptr) {
    struct T { long long key = -2; ImTextureID id = 0; int w = 0, h = 0; };
    static std::map<std::string, T> cache;
    long long key = fileMtime(path) * 1000 + g_skins.previewSerial();
    T& t = cache[path];
    if (t.key != key) {
        if (t.id) SDL_DestroyTexture((SDL_Texture*)(intptr_t)t.id);
        t = T();
        t.key = key;
        std::string b = path.empty() ? std::string() : readFile(path);
        if (!b.empty()) t.id = ui::textureFromImage(b, &t.w, &t.h);
    }
    if (w) *w = t.w;
    if (h) *h = t.h;
    return t.id;
}
/** Vẽ ảnh vừa khung (giữ tỉ lệ), không có ảnh => chữ "Chưa có ảnh". */
static void drawPreview(ImDrawList* dl, ImTextureID tex, int tw, int th, ImVec2 a, ImVec2 b, bool bg = true) {
    if (bg) dl->AddRectFilled(a, b, ui::col(ui::SURFACE2), 8);
    if (!tex || tw <= 0 || th <= 0) {
        if (!bg) return;
        const char* t = "Chưa có ảnh";
        ImVec2 ts = ImGui::CalcTextSize(t);
        dl->AddText(ImVec2((a.x + b.x - ts.x) * .5f, (a.y + b.y - ts.y) * .5f), ui::col(ui::SUB), t);
        return;
    }
    float bw = b.x - a.x, bh = b.y - a.y, s = std::min(bw / tw, bh / th);
    ImVec2 o(a.x + (bw - tw * s) * .5f, a.y + (bh - th * s) * .5f);
    dl->AddImage(tex, o, ImVec2(o.x + tw * s, o.y + th * s));
}
// Ngón tay đầu tiên (toạ độ thực, giao diện ảo): chuột giả lập của SDL chỉ có số nguyên (điểm màn hình) nên vuốt bị giật từng nấc.
static bool g_fingerDown = false;
static float g_fingerY = 0.f;
static SDL_FingerID g_fingerId = 0;
static bool g_touchScrolling = false;   // đang vuốt / đang trượt quán tính (không tô sáng hàng dưới ngón tay)

/**
 * Vuốt để cuộn (ImGui chỉ cuộn bằng con lăn chuột), giống cuộn của iOS:
 *  - kéo dọc quá 3 điểm => danh sách bám theo ngón tay (vị trí tuyệt đối, tính từ lúc chạm), huỷ nút đang bấm;
 *  - thả tay lúc đang vuốt nhanh => trượt tiếp theo quán tính rồi tắt dần;
 *  - chạm lúc đang trượt => dừng ngay; chạm đó không bấm nhầm vào game, nhưng kéo tiếp vẫn cuộn bình thường.
 */
static void touchScroll() {
    ImGuiIO& io = ImGui::GetIO();
    ImGuiContext& g = *GImGui;
    static bool dragging = false, stopTap = false;
    static ImGuiWindow* win = nullptr;      // cửa sổ dưới ngón tay lúc chạm
    static ImGuiWindow* target = nullptr;   // cửa sổ cuộn được đang vuốt
    static ImGuiWindow* coast = nullptr;    // cửa sổ đang trượt quán tính
    static float startX = 0, startY = 0, anchorScroll = 0, vel = 0;   // vel: điểm / giây, dương = cuộn xuống
    struct Sample { double t; float y; };
    static Sample hist[10];
    static int hn = 0;
    const double tnow = SDL_GetTicks64() / 1000.0;
    const float dt = std::max(1.f / 240.f, std::min(io.DeltaTime, 1.f / 20.f));
    const bool down = io.MouseDown[0];
    const float y = g_fingerDown ? g_fingerY : io.MousePos.y;
    if (down) {
        if (io.MouseClicked[0]) {
            stopTap = coast != nullptr && std::fabs(vel) > 40.f;
            coast = nullptr; vel = 0; dragging = false; target = nullptr; hn = 0;
            win = g.HoveredWindow; startX = io.MousePos.x; startY = y;
        } else if (stopTap && !dragging && g.ActiveId) ImGui::ClearActiveID();   // chạm để dừng: không cho bấm nút bên dưới
        if (win) {
            if (hn == 10) { for (int k = 1; k < 10; ++k) hist[k - 1] = hist[k]; hn = 9; }
            hist[hn++] = {tnow, y};
            if (!dragging) {
                float dy = y - startY, dx = io.MousePos.x - startX;
                if (std::fabs(dy) > 3.f && std::fabs(dy) > std::fabs(dx)) {
                    ImGuiWindow* w = win;
                    while (w && w->ScrollMax.y <= 0 && (w->Flags & ImGuiWindowFlags_ChildWindow)) w = w->ParentWindow;
                    if (w && w->ScrollMax.y > 0) { dragging = true; target = w; anchorScroll = w->Scroll.y; }
                }
            }
            if (dragging) {
                ImGui::SetScrollY(target, std::max(0.f, std::min(target->ScrollMax.y, anchorScroll - (y - startY))));
                if (g.ActiveId) ImGui::ClearActiveID();
            }
        }
    } else {
        if (dragging && target) {   // thả tay: vận tốc trong ~100 ms cuối (tay đã dừng thì không trượt)
            float v = 0;
            int a = hn - 1;
            while (a > 0 && hist[hn - 1].t - hist[a - 1].t <= 0.10) --a;
            if (hn >= 2 && hist[hn - 1].t - hist[a].t > 0.02 && tnow - hist[hn - 1].t < 0.08)
                v = -(hist[hn - 1].y - hist[a].y) / (float)(hist[hn - 1].t - hist[a].t);
            if (std::fabs(v) > 250.f) { coast = target; vel = std::max(-6000.f, std::min(6000.f, v)); }
        }
        dragging = false; win = nullptr; target = nullptr; stopTap = false; hn = 0;
        if (coast) {
            if (std::fabs(vel) < 25.f || coast->ScrollMax.y <= 0) { coast = nullptr; vel = 0; }
            else {
                float ny = std::max(0.f, std::min(coast->ScrollMax.y, coast->Scroll.y + vel * dt));
                ImGui::SetScrollY(coast, ny);
                if (ny <= 0 || ny >= coast->ScrollMax.y) { coast = nullptr; vel = 0; }
                else vel *= std::exp(-dt * 3.2f);   // tắt dần
            }
        }
    }
    g_touchScrolling = dragging || coast != nullptr;
}

static void padReloadSkin() { if (g_ren) g_pad.loadSkin(g_ren, padSkinDirs()); g_padDirty = true; }
static void padSaveCfg() {
    A.cfg.set("pad_alpha", std::to_string((int)std::lround(g_padAlpha * 100)));
    A.cfg.set("pad_size", std::to_string((int)std::lround(g_padSize * 100)));
    A.cfg.set("pad_skin", g_padSkin);
    A.cfg.set("pad_hide_ctrl", g_padHideWithController ? "1" : "0");
    A.cfg.save();
    g_padDirty = true;
}
#endif

static double now() { return SDL_GetTicks64() / 1000.0; }
static void toast(const std::string& s) { A.toast = s; A.toastUntil = now() + 3.5; }
static void stopReplay();
static void startVoice();
static void applyTurbo();
static void resetGameUi();
static void tickGameNet();

// ---------------------------------------------------------------- phím
static const char* BTN_NAMES[B_COUNT] = {"Lên", "Xuống", "Trái", "Phải", "Bỏ xu", "Bắt đầu", "A", "B", "C", "D", "E", "F"};
static const int DEFAULT_KEYS[B_COUNT] = {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_5,
                                          SDL_SCANCODE_1, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V,
                                          SDL_SCANCODE_A, SDL_SCANCODE_S};

/** Mã phím trong ánh xạ: < 1000 = phím bàn phím (SDL scancode), 1000 + n = nút tay cầm n (SDL_GameControllerButton). */
static const int PAD_CODE = 1000;
/** Khoá cấu hình: người chơi 1 giữ tên cũ key_<i>, người chơi 2..4 = key_p<n>_<i>. */
static std::string keyCfgName(int p, int i) { return p == 0 ? "key_" + std::to_string(i) : "key_p" + std::to_string(p + 1) + "_" + std::to_string(i); }
static std::string keyName(int code) {
    if (code >= PAD_CODE) {
        const char* n = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)(code - PAD_CODE));
        return std::string("Tay cầm: ") + (n ? n : std::to_string(code - PAD_CODE).c_str());
    }
    return code > 0 ? SDL_GetScancodeName((SDL_Scancode)code) : "";
}

static void loadKeys() {
    for (int p = 0; p < 4; ++p)
        for (int i = 0; i < B_COUNT; ++i) {
            std::string v = A.cfg.get(keyCfgName(p, i));
            A.keys[p][i] = v.empty() ? (p == 0 ? DEFAULT_KEYS[i] : 0) : atoi(v.c_str());
        }
}
static const int DEFAULT_COMBO_KEYS[COMBO_SLOTS] = {SDL_SCANCODE_D, SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_B};
static const int DEFAULT_MACRO_KEYS[MACRO_MAX] = {SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_R, SDL_SCANCODE_T, SDL_SCANCODE_Y};

static void loadExtraKeys() {
    { std::string v = A.cfg.get("voice_key"); A.voiceKey = v.empty() ? SDL_SCANCODE_GRAVE : atoi(v.c_str()); }
    { std::string v = A.cfg.get("turbo_key"); A.turboKey = v.empty() ? SDL_SCANCODE_F3 : atoi(v.c_str()); }
    for (int i = 0; i < COMBO_SLOTS; ++i) { std::string v = A.cfg.get("combo_key_" + std::to_string(i)); A.comboKeys[i] = v.empty() ? DEFAULT_COMBO_KEYS[i] : atoi(v.c_str()); }
    for (int i = 0; i < MACRO_MAX; ++i) { std::string v = A.cfg.get("macro_key_" + std::to_string(i)); A.macroKeys[i] = v.empty() ? DEFAULT_MACRO_KEYS[i] : atoi(v.c_str()); }
}

static void saveKeys() {
    for (int p = 0; p < 4; ++p)
        for (int i = 0; i < B_COUNT; ++i) A.cfg.set(keyCfgName(p, i), std::to_string(A.keys[p][i]));
    for (int i = 0; i < COMBO_SLOTS; ++i) A.cfg.set("combo_key_" + std::to_string(i), std::to_string(A.comboKeys[i]));
    for (int i = 0; i < MACRO_MAX; ++i) A.cfg.set("macro_key_" + std::to_string(i), std::to_string(A.macroKeys[i]));
    A.cfg.set("voice_key", std::to_string(A.voiceKey));
    A.cfg.set("turbo_key", std::to_string(A.turboKey));
    A.cfg.save();
}

/** Nạp lại phím gộp + macro theo game đang chơi. */
static void reloadGameKeys() {
    A.combos = loadCombos(A.cfg, A.game.set());
#ifdef FBA_IOS
    for (auto& c : A.combos) c &= ~(1u << B_START);   // iPhone: phím gộp không có Start
#endif
    A.macros = loadMacros(A.cfg, activeMacroProject(A.cfg, A.game.set()));
}

static void runMacro(int i) {
    if (i < 0 || i >= (int)A.macros.size()) return;
    std::vector<uint32_t> frames;
    for (auto& st : A.macros[i].steps) { uint32_t r = A.game.toRetro(st.mask); for (int k = 0; k < st.frames && frames.size() < 1200; ++k) frames.push_back(r); }
    Engine::get().runMacro(0, frames);
}

/** Phím 4 người chơi (giống Android GameActivity.updateInput): phím gán ở người chơi 2..4 luôn điều khiển người chơi đó;
 *  phím của người chơi 1 + nút tay cầm thứ N => người chơi N; nút tay cầm chưa gán ở đâu dùng mặc định (A B X Y RB LB = A–F). */
static void readInputs(uint32_t out[4]) {
    for (int p = 0; p < 4; ++p) out[p] = 0;
    const Uint8* ks = SDL_GetKeyboardState(nullptr);
    for (int p = 0; p < 4; ++p)
        for (int i = 0; i < B_COUNT; ++i) {
            int k = A.keys[p][i];
            if (k > 0 && k < SDL_NUM_SCANCODES && ks[k]) out[p] |= 1u << i;
        }
    uint32_t& m = out[0];
    // phím gộp: bấm 1 phím = nhiều nút cùng lúc
    for (int i = 0; i < COMBO_SLOTS && i < (int)A.combos.size(); ++i)
        if (A.combos[i] && A.comboKeys[i] > 0 && A.comboKeys[i] < SDL_NUM_SCANCODES && ks[A.comboKeys[i]]) m |= A.combos[i];
#ifdef FBA_IOS
    m |= g_pad.mask();
#endif
    static const uint32_t kDefault[SDL_CONTROLLER_BUTTON_MAX] = {
        1u << B_A, 1u << B_B, 1u << B_C, 1u << B_D,               // A B X Y
        1u << B_COIN, 0, 1u << B_START, 0, 0,                     // Back, Guide, Start, L3, R3
        1u << B_F, 1u << B_E,                                     // LB, RB
        1u << B_UP, 1u << B_DOWN, 1u << B_LEFT, 1u << B_RIGHT};    // D-pad
    for (size_t j = 0; j < A.pads.size(); ++j) {
        SDL_GameController* c = A.pads[j];
        uint32_t& pm = out[std::min<size_t>(j, 3)];   // tay cầm thứ 1 = người chơi 1, thứ 2 = người chơi 2…
        for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; ++b) {
            if (!SDL_GameControllerGetButton(c, (SDL_GameControllerButton)b)) continue;
            bool mapped = false;
            for (int p = 0; p < 4; ++p)
                for (int i = 0; i < B_COUNT; ++i)
                    if (A.keys[p][i] == PAD_CODE + b) { (p == 0 ? pm : out[p]) |= 1u << i; mapped = true; }
            if (!mapped && b < (int)(sizeof kDefault / sizeof kDefault[0])) pm |= kDefault[b];
        }
        int ax = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), ay = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
        if (ay < -16000) pm |= 1u << B_UP;
        if (ay > 16000) pm |= 1u << B_DOWN;
        if (ax < -16000) pm |= 1u << B_LEFT;
        if (ax > 16000) pm |= 1u << B_RIGHT;
        // cò L2 / R2 (chỉ game PS1 dùng: bit B_G / B_H, game khác bỏ qua)
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) pm |= 1u << B_G;
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) pm |= 1u << B_H;
    }
}

// ---------------------------------------------------------------- âm thanh
static void audioCb(void*, Uint8* stream, int len) {
    Engine::get().pullAudio((int16_t*)stream, (size_t)len / 4);
    int v = A.volume;
    if (v < 100) { int16_t* s = (int16_t*)stream; for (int i = 0; i < len / 2; ++i) s[i] = (int16_t)(s[i] * v / 100); }
}
static void openAudio() {
    if (A.audio) { SDL_CloseAudioDevice(A.audio); A.audio = 0; }
    FrameInfo fi = Engine::get().frameInfo();
    SDL_AudioSpec want{}, have{};
    want.freq = (int)std::lround(fi.sampleRate > 0 ? fi.sampleRate : 48000);
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audioCb;
    A.audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (A.audio) SDL_PauseAudioDevice(A.audio, 0);
}
static void closeAudio() { if (A.audio) { SDL_CloseAudioDevice(A.audio); A.audio = 0; } }

// ---------------------------------------------------------------- vào / ra game
static void applyIgsHud();   // bật HUD trợ lý IGS theo game vừa nạp (định nghĩa sau)
static void enterGame() {
    openAudio();
    reloadGameKeys();
    A.back = A.screen == App::PLAYING ? A.back : A.screen;
    A.screen = App::PLAYING;
    A.menuOpen = false;
    applyTurbo();
    Engine::get().gameSpeed(1);   // mỗi game bắt đầu ở tốc độ x1
    applyIgsHud();                // bật HUD nếu là game IGS hỗ trợ
#ifdef FBA_IOS
    iosKeepAwake(true);
    g_pad.releaseAll();
    g_padDirty = true;
    applyOrientation();
#endif
}

static void leaveGame() {
    if (A.replayOn) stopReplay();
    A.voice.stop();
    closeAudio();
    A.room.close();
    A.game.stop();
    A.pendingInvite.clear();
    resetGameUi();
    A.pending = App::NONE;
    A.screen = A.back == App::PLAYING ? App::LIBRARY : A.back;
    A.menuOpen = A.showDip = A.showCheat = A.showCombo = A.showMacro = false;
#ifdef FBA_IOS
    clearRootLinks();   // liên kết tạm tới game ở thư mục con
    iosKeepAwake(false);
    if (g_pad.editing()) g_pad.setEditing(false);
    g_pad.releaseAll();
    applyOrientation();
#endif
}

/** Tải các ROM còn thiếu (game + game gốc + BIOS) rồi làm tiếp `then`. */
static void fetchThen(const std::vector<std::string>& games, bool force, std::function<void()> then) {
    if (games.empty()) { then(); return; }
    A.afterFetch = then;
    A.fetch.start(A.paths.romDir, games, force);
}

/** RomData cho zip (bản hack / đổi tên): .dat của người dùng, bản vá tải ngầm, .dat nằm trong zip. "" = driver gốc. */
static std::string g_datErr;
static std::string g_over;   // zip đã tách / ghép dùng thay zip của người chơi (lần nạp tới)
static std::string repackDir() { return joinPath(A.base, "repack"); }

/** Cách nạp zip trên máy này (chơi một mình / tạo phòng) — giống loadArcade bên Android:
 *  ROM đóng gói kiểu cũ => tách / ghép; zip lạ => RomData (người dùng / bản vá / trong zip / tự nhận dạng);
 *  zip khớp TRỌN một driver (chỉ khác tên) => chạy dưới đúng tên driver (//@alias). */
static std::string localDat(const std::string& set) {
    g_over.clear(); g_datErr.clear();
    if (isCoreOnlyDriver(set, &A.patches)) {
        // driver riêng trong lõi: app không biết game này (trước đây tự nhận dạng nhầm thành kovplusa) => nạp thẳng zip.
        // romdata_auto do app tự tạo trước đây (ép chạy driver khác) thì bỏ; file người dùng khoá (pinned) thì giữ nguyên trên đĩa.
        if (RomMatch::pinnedDriver(A.paths.romDir, set).empty()) removeTree(joinPath(joinPath(A.paths.romDir, "romdata_auto"), set + ".dat"));
        return "";
    }
    RomMatch::Repacked rp;
    if (RomMatch::repack(A.paths.romDir, set, repackDir(), rp)) { g_over = rp.zip; return rp.dat.empty() ? "//@alias:" + rp.drv : rp.dat; }
    if (A.db.has(set)) return "";
    bool ap = false;
    std::string dat = findRomData(A.paths.romDir, set, A.db, &A.patches, g_datErr, &ap);
    if (dat.empty()) return "";
    if (ap) {
        std::string drv;
        for (auto& l : split(dat, '\n')) if (startsWith(trim(l), "DrvName:")) drv = trim(trim(l).substr(8));
        if (!drv.empty() && A.db.has(drv) && RomMatch::exactDriver(A.paths.romDir, set, drv)) return "//@alias:" + drv;
    }
    return dat;
}

/** Vào phòng / xem lại: chạy y hệt driver của chủ phòng — zip đã tách / ghép nếu chủ phòng dùng. "" = được. */
static std::string prepareHostDat(const std::string& set, const std::string& dat) {
    RomMatch::Repacked rp;
    if (startsWith(dat, "//@alias:")) {
        std::string drv = trim(dat.substr(9));
        if (!A.db.has(drv) && !isCoreOnlyDriver(drv, &A.patches)) return "Chủ phòng chạy bằng driver " + drv + " nhưng lõi FBNeo của bạn không có driver này.";
        if (RomMatch::repack(A.paths.romDir, set, repackDir(), rp) && rp.drv == drv && rp.dat.empty()) A.game.setZipOverride(rp.zip);
    } else if (startsWith(dat, "//@merge")) {
        if (!RomMatch::repack(A.paths.romDir, set, repackDir(), rp) || rp.dat.empty())
            return "ROM " + set + " của bạn khác phiên bản với chủ phòng nên không chạy được.\nHãy tải lại " + set + ".zip.";
        A.game.setZipOverride(rp.zip);
    }
    return "";
}

/** Tên nhật ký nạp game (saves/<game>.<loại>.load.log). */
static std::string loadLogName(const RomEntry& r) {
    return r.set + (r.pak ? ".pak.load.log" : r.sys == SYS_NES ? ".nes.load.log" : r.sys == SYS_SNES ? ".snes.load.log"
                    : r.sys == SYS_PS1 ? ".ps1.load.log" : ".zip.load.log");
}

#ifdef FBA_IOS
/** ROM NES / SNES: file rời dùng thẳng; nằm trong zip => giải nén vào Documents/cache/console/<game>.<đuôi> (giữ lại cho lần sau). */
static std::string consoleRomPath(const RomEntry& r, std::string& err) {
    if (r.inner.empty()) return r.file;
    std::string ext = r.inner.substr(r.inner.find_last_of('.'));
    std::string dir = joinPath(joinPath(A.base, "cache"), "console");
    std::string out = joinPath(dir, r.set + lower(ext));
    long long zt = fileMtime(r.file);
    if (fileExists(out) && fileMtime(out) >= zt && fileSize(out) > 0) return out;
    std::string inner = r.inner;
    size_t sl = inner.find_last_of("/\\");
    if (sl != std::string::npos) inner = inner.substr(sl + 1);
    std::string data;
    if (!zipReadEntry(r.file, inner, data, 64u << 20) || data.empty()) { err = "Không giải nén được " + r.inner + " trong " + baseName(r.file); return ""; }
    makeDirs(dir);
    if (!writeFile(out, data)) { err = "Không ghi được " + out; return ""; }
    return out;
}
#endif

static void playOffline(const RomEntry& r) {
#ifdef FBA_IOS
    const std::string logPath = joinPath(A.paths.saves, loadLogName(r));
    writeFile(logPath, "Đang chuẩn bị " + baseName(r.file) + "…\n");
    auto loadError = [&](const std::string& error) {
        writeFile(logPath, readFile(logPath) + "\n" + error);
        A.modalMsg = error;
    };
#else
    auto loadError = [](const std::string& error) { A.modalMsg = error; };
#endif
    if (r.pak) {   // OpenBOR: nạp thẳng file .pak bằng lõi AnyBOR (+ tuỳ chọn OpenBOR đã lưu riêng game này)
        std::string ov = A.cfg.get("obopt_" + r.set);
        for (auto& ch : ov) if (ch == ';') ch = '\n';
        std::string err = A.game.loadPak(A.paths, r.file, ov);
        if (!err.empty()) { loadError(err); return; }
        enterGame();
        return;
    }
#ifdef FBA_IOS
    if (r.sys != SYS_ARCADE) {   // NES (fceumm) / SNES (snes9x)
        std::string err;
        std::string rom = consoleRomPath(r, err);
        if (rom.empty()) { loadError(err); return; }
        std::string ov = r.sys == SYS_PS1 ? A.cfg.get("psopt_" + r.set) : "";   // tuỳ chọn PS1 đã lưu riêng game
        for (auto& ch : ov) if (ch == ';') ch = '\n';
        err = A.game.loadConsole(A.paths, r.sys, rom, r.set, ov);
        if (!err.empty()) { loadError(err); return; }
        enterGame();
        return;
    }
#endif
#ifdef FBA_IOS
    ensureRootLinks(r);
#endif
    std::string dat = localDat(r.set);
    if (!A.db.has(r.set) && dat.empty() && !g_datErr.empty()) { loadError(g_datErr); return; }
    auto miss = missingZips(A.db, A.paths.romDir, r.set);
    for (auto& line : split(dat, '\n'))
        if (startsWith(line, "//@base:")) { std::string b = trim(line.substr(8)); if (!fileExists(joinPath(A.paths.romDir, b + ".zip"))) miss.push_back(b); }
    if (!miss.empty()) { fetchThen(miss, false, [r] { playOffline(r); }); return; }
    if (!g_over.empty()) A.game.setZipOverride(g_over);
    std::string err = A.game.load(A.paths, r.set, dat, "", false);
    if (!err.empty() && dat.empty() && A.db.has(r.set)) {
        // zip trùng tên driver nhưng vài file đã sửa: tự viết RomData trỏ tới chính các file trong zip
        std::string hack = RomMatch::ensureKnownHack(A.paths.romDir, r.set);
        if (!hack.empty()) err = A.game.load(A.paths, r.set, hack, "", false);
    }
    if (!err.empty()) { loadError(err); return; }
    if (!A.game.notice.empty()) { toast(A.game.notice); A.game.notice.clear(); }
    enterGame();
}

/** Dòng cheat của chủ phòng (cuối dat phòng) => (dat thật, file .ini). */
static void splitCheats(const std::string& dat, std::string& rest, std::string& ini) {
    rest.clear(); ini.clear();
    for (auto& line : split(dat, '\n')) {
        if (startsWith(line, CHEAT_TAG)) { std::string z = base64Decode(trim(line.substr(strlen(CHEAT_TAG)))); zlibInflate(z, ini); continue; }
        if (!rest.empty()) rest += "\n";
        rest += line;
    }
    while (!rest.empty() && (rest.back() == '\n' || rest.back() == '\r')) rest.pop_back();
}

static void startJoin(const std::string& code, bool watch) {
    A.pendingCode = code;
    A.pendingWatch = watch;
    A.pending = App::JOIN_INFO;
    A.joinPass[0] = 0;
    A.lobby.requestRoomInfo(code);
}

static void createRoom(const RomEntry& r, const std::string& title, const std::string& pass, int delay) {
#ifdef FBA_IOS
    ensureRootLinks(r);
#endif
    std::string dat = localDat(r.set);
    if (!A.db.has(r.set) && dat.empty() && !isCoreOnlyDriver(r.set, &A.patches)) {
        A.modalMsg = r.set + " là bản hack / ROM đổi tên chưa nhận dạng được.\n" + g_datErr;
        return;
    }
    auto miss = missingZips(A.db, A.paths.romDir, r.set);
    for (auto& line : split(dat, '\n'))
        if (startsWith(line, "//@base:")) { std::string b = trim(line.substr(8)); if (!fileExists(joinPath(A.paths.romDir, b + ".zip"))) miss.push_back(b); }
    if (!miss.empty()) { fetchThen(miss, false, [r, title, pass, delay] { createRoom(r, title, pass, delay); }); return; }
    if (!g_over.empty()) A.game.setZipOverride(g_over);
    std::string err = A.game.load(A.paths, r.set, dat, "", true, true);
    if (!err.empty() && dat.empty()) {
        std::string hack = RomMatch::ensureKnownHack(A.paths.romDir, r.set);
        if (!hack.empty()) { dat = hack; err = A.game.load(A.paths, r.set, dat, "", true, true); }
    }
    if (!err.empty()) { A.modalMsg = err; return; }
    RoomConn::Params p;
    p.server = A.lobby.server(); p.session = A.lobby.me().session;
    p.game = r.set; p.fingerprint = A.game.fingerprint(); p.title = title; p.dat = dat; p.password = pass;
    p.delay = delay; p.maxPlayers = A.game.playerCount();
    const GameMeta* gm = A.db.get(r.set);
    p.record = isFightingGame(joinPath(A.base, "data"), r.set, gm ? gm->parent : "");
    A.room.start(p);
    A.pending = App::CREATE_CONNECT;
    enterGame();
}

static void continueJoin(const RoomInfo& info) {
#ifdef FBA_IOS
    ensureRootLinksFor(info.game);
#endif
    std::string dat, ini;
    splitCheats(info.dat, dat, ini);
    // thiếu ROM (hoặc game gốc / BIOS, hoặc zip gốc mà bản hack cần): tự tải từ Drive rồi vào tiếp
    auto miss = missingZips(A.db, A.paths.romDir, info.game);
    for (auto& line : split(dat, '\n'))
        if (startsWith(line, "//@base:")) { std::string b = trim(line.substr(8)); if (!fileExists(joinPath(A.paths.romDir, b + ".zip"))) miss.push_back(b); }
    if (!miss.empty()) {
        A.pending = App::NONE;
        std::string code = A.pendingCode; bool watch = A.pendingWatch; std::string pw = A.joinPass;
        fetchThen(miss, false, [info, code, watch, pw] {
            A.pendingCode = code; A.pendingWatch = watch; strncpy(A.joinPass, pw.c_str(), sizeof A.joinPass - 1);
            A.pending = App::JOIN_INFO;
            continueJoin(info);
        });
        return;
    }
    A.lastJoinGame = info.game;
    std::string err = prepareHostDat(info.game, dat);
    if (!err.empty()) { A.pending = App::NONE; A.modalMsg = err; return; }
    err = A.game.load(A.paths, info.game, dat, ini, true, true);
    if (!err.empty()) { A.pending = App::NONE; A.modalMsg = err; return; }
    RoomConn::Params p;
    p.server = A.lobby.server(); p.session = A.lobby.me().session;
    p.game = info.game; p.fingerprint = A.game.fingerprint(); p.title = info.title;
    p.code = A.pendingCode; p.spectator = A.pendingWatch; p.password = A.joinPass;
    A.room.start(p);
    A.pending = App::JOIN_CONNECT;
    enterGame();
}

static void tickOnline() {
    if (A.pending == App::JOIN_INFO) {
        RoomInfo in = A.lobby.roomInfo(A.pendingCode);
        if (in.done) {
            if (!in.found) { A.pending = App::NONE; A.modalMsg = "Phòng đã đóng."; }
            else if (in.locked && !A.joinPass[0]) {
                // hỏi mật khẩu (vẽ trong uiOnline)
            } else continueJoin(in);
        }
    }
    if (A.pending == App::JOIN_CONNECT || A.pending == App::CREATE_CONNECT) {
        auto st = A.room.state();
        if (st == RoomConn::FAILED) {
            std::string e = A.room.error();
            bool joining = A.pending == App::JOIN_CONNECT;
            std::string code = A.pendingCode, game = A.lastJoinGame;
            bool watch = A.pendingWatch;
            leaveGame();
            bool wrongRom = e.find("khác với chủ phòng") != std::string::npos || e.find("khác phiên bản") != std::string::npos;
            if (joining && wrongRom && !game.empty() && A.retriedCode != code) {
                // ROM khác bản chủ phòng: tải đè bản trên Drive rồi vào lại phòng
                A.retriedCode = code;
                toast("ROM " + game + " khác bản chủ phòng — đang tải đè bản mới…");
                fetchThen({game}, true, [code, watch] { startJoin(code, watch); });
                return;
            }
            A.modalMsg = e.empty() ? "Không vào được phòng" : e;
        } else if (st == RoomConn::GO) {
            GoInfo g;
            int fd = A.room.takeSocket(g);
            if (fd < 0 || !A.game.netStart(fd, g)) { leaveGame(); A.modalMsg = "Không bắt đầu được game online"; return; }
            A.pending = App::NONE;
            toast(g.slot < 0 ? "Đang xem trận" : "Bạn là người chơi " + std::to_string(g.slot + 1));
            startVoice();
            if (!A.pendingInvite.empty()) { Writer w; w.str(A.pendingInvite); A.game.netSend(Proto::INVITE, w.b); A.pendingInvite.clear(); }
        }
    }
    if (A.game.netActive()) {
        A.game.pollNet();
        tickGameNet();
        if (!A.game.notice.empty()) { toast(A.game.notice); A.game.notice.clear(); }
    }
    for (auto& n : A.lobby.takeNotices()) toast(n);
}

// ---------------------------------------------------------------- vẽ game
static SDL_FRect g_gameRect{0, 0, 0, 0};   // khung hình game trên màn hình (điểm giao diện) — HUD IGS vẽ đè theo khung này

static void drawGame(SDL_Renderer* r, int W, int H, int top) {
    auto& e = Engine::get();
    uint64_t serial = A.frameSerial;
    const bool ai = A.smooth == 3;
    int fw = 0, fh = 0;
    bool fresh = e.withFrame(A.frameSerial, [&](const uint32_t* px, int w, int h) {
        fw = w; fh = h;
        if (ai) { A.frameCopy.assign(px, px + (size_t)w * h); return; }   // phóng to AI làm sau, không giữ khoá của lõi
        if (!A.tex || w != A.texW || h != A.texH) {
            if (A.tex) SDL_DestroyTexture(A.tex);
            A.tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, w, h);
            A.texW = w; A.texH = h;
        }
        SDL_UpdateTexture(A.tex, nullptr, px, w * 4);
    }, serial);
    A.frameSerial = serial;
    if (ai && fresh && fw > 0 && fh > 0 && (int)A.frameCopy.size() == fw * fh) {
        AiScale::upscale2x(A.frameCopy.data(), fw, fh, A.aiBuf);
        if (!A.tex || fw * 2 != A.texW || fh * 2 != A.texH) {
            if (A.tex) SDL_DestroyTexture(A.tex);
            A.tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, fw * 2, fh * 2);
            A.texW = fw * 2; A.texH = fh * 2;
        }
        SDL_UpdateTexture(A.tex, nullptr, A.aiBuf.data(), fw * 2 * 4);
    }
    if (!A.tex) return;
    SDL_SetTextureScaleMode(A.tex, SDL_ScaleModeLinear);
    H -= top;
    FrameInfo fi = e.frameInfo();
    bool rot = fi.rotation & 1;
    float aspect = fi.aspect > 0.1f ? fi.aspect : 4.f / 3.f;
    if (A.aspectMode == 1) aspect = 4.f / 3.f;
    else if (A.aspectMode == 2) aspect = 16.f / 9.f;
    float dw = (float)W, dh = dw / aspect;
    if (dh > H) { dh = (float)H; dw = dh * aspect; }
    if (A.aspectMode == 3) { dw = (float)W; dh = (float)H; }   // full: căng kín
    SDL_FRect dst{(W - dw) / 2, top + (H - dh) / 2, dw, dh};
#ifdef FBA_IOS
    if (H > W) {   // iPhone dọc (giống Android): hình game sát trên (dưới tai thỏ), phím ảo ở phần dưới
        float st = g_topInset * (float)W / std::max(1.f, ImGui::GetIO().DisplaySize.x);   // điểm ảo => điểm ảnh
        if (A.aspectMode == 3) { dh = std::min(dh, H * 0.5f); dst.h = dh; }
        dst.y = top + st;
        g_videoBottomPx = dst.y + dh;
    } else g_videoBottomPx = 0;
#endif
    {   // khung hình game theo điểm giao diện (HUD IGS vẽ đè): đổi từ điểm ảnh sang điểm ImGui
        float sc = ImGui::GetIO().DisplaySize.x > 0 ? W / ImGui::GetIO().DisplaySize.x : 1.f;
        if (sc <= 0.f) sc = 1.f;
        g_gameRect = SDL_FRect{dst.x / sc, dst.y / sc, dst.w / sc, dst.h / sc};
    }
    if (rot) {   // màn dọc: vẽ khung chưa xoay rồi quay
        float rw = dh, rh = dw;   // kích thước trước khi xoay
        SDL_FRect d2{(W - rw) / 2, dst.y + (dh - rh) / 2, rw, rh};
        SDL_RenderCopyExF(r, A.tex, nullptr, &d2, -90.0 * fi.rotation, nullptr, SDL_FLIP_NONE);
    } else SDL_RenderCopyF(r, A.tex, nullptr, &dst);
}

// ---------------------------------------------------------------- giao diện (giống app Android)
static bool g_quit = false;
static bool g_fullscreen = false;
static SDL_Window* g_win = nullptr;
static float g_menuH = 0;
static bool g_showPatchNotes = false;
static bool g_showAbout = false, g_showHelp = false, g_showDriveDl = false, g_showKeys = false, g_showTurbo = false, g_showHud = false;
static bool g_infoOpen = false;
static RomEntry g_info;
static int g_onlineTab = 0;
static bool g_creating = false;

static void setFullscreen(bool on) {
    g_fullscreen = on;
    SDL_SetWindowFullscreen(g_win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

static const char* kAspectNames[] = {"Gốc (theo game)", "4:3", "16:9", "Full (căng kín)"};
static void setSmooth(int m) { A.smooth = m == 3 ? 3 : 1; A.cfg.set("smooth", std::to_string(A.smooth)); A.cfg.save(); }
static void setAspect(int m) { A.aspectMode = m; A.cfg.set("aspect", std::to_string(m)); A.cfg.save(); }

static int g_romRev = 0;   // tăng mỗi lần quét lại danh sách game (để bộ lọc tìm kiếm biết mà tính lại)
#ifdef FBA_IOS
static std::map<std::string, std::string> g_gameIcons;
static std::map<std::string, ImTextureID> g_gameIconTextures;

/**
 * Nạp icon game ở luồng nền: đọc file + giải mã ảnh + thu nhỏ (<= 128 px) ngoài luồng vẽ, luồng chính chỉ việc tạo texture
 * (tối đa vài ảnh mỗi khung hình). Trước đây mỗi dòng game vừa cuộn tới là đọc + giải mã ngay trong lúc vẽ => khựng khi cuộn.
 */
struct IconLoader {
    struct Done { std::string path; std::vector<unsigned char> px; int w = 0, h = 0; };
    std::mutex mu;
    std::condition_variable cv;
    std::deque<std::string> queue;
    std::set<std::string> pending;   // đang chờ / đang giải mã / chờ tạo texture
    std::vector<Done> done;
    bool started = false;

    void work() {
        for (;;) {
            std::string path;
            {
                std::unique_lock<std::mutex> lk(mu);
                cv.wait(lk, [&] { return !queue.empty(); });
                path = queue.front(); queue.pop_front();
            }
            Done d; d.path = path;
            std::string bytes = readFile(path);
            int w = 0, h = 0;
            unsigned char* px = bytes.empty() ? nullptr : ui::decodeImage(bytes, &w, &h);
            if (px && w > 0 && h > 0) {
                int k = std::max(1, (std::max(w, h) + 127) / 128);   // thu nhỏ theo khối k x k (lấy trung bình)
                int tw = std::max(1, w / k), th = std::max(1, h / k);
                d.px.resize((size_t)tw * th * 4);
                for (int y = 0; y < th; ++y)
                    for (int x = 0; x < tw; ++x) {
                        unsigned sum[4] = {0, 0, 0, 0}; int cnt = 0;
                        for (int j = 0; j < k && y * k + j < h; ++j)
                            for (int i = 0; i < k && x * k + i < w; ++i) {
                                const unsigned char* q = px + ((size_t)(y * k + j) * w + (x * k + i)) * 4;
                                for (int c = 0; c < 4; ++c) sum[c] += q[c];
                                ++cnt;
                            }
                        unsigned char* o = d.px.data() + ((size_t)y * tw + x) * 4;
                        for (int c = 0; c < 4; ++c) o[c] = (unsigned char)(cnt ? sum[c] / cnt : 0);
                    }
                d.w = tw; d.h = th;
            }
            if (px) free(px);
            std::lock_guard<std::mutex> lk(mu);
            done.push_back(std::move(d));
        }
    }
    void request(const std::string& path) {
        std::lock_guard<std::mutex> lk(mu);
        if (!pending.insert(path).second) return;
        queue.push_back(path);
        if (!started) { started = true; std::thread([this] { work(); }).detach(); }
        cv.notify_one();
    }
    /** Gọi ở luồng chính mỗi khung hình: tạo texture cho tối đa [maxN] ảnh đã giải mã xong. */
    void pump(int maxN) {
        std::vector<Done> ready;
        {
            std::lock_guard<std::mutex> lk(mu);
            while (!done.empty() && (int)ready.size() < maxN) { ready.push_back(std::move(done.back())); done.pop_back(); }
        }
        for (auto& d : ready) {
            ImTextureID id = 0;
            if (d.w > 0 && g_ren) {
                if (SDL_Texture* t = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, d.w, d.h)) {
                    SDL_UpdateTexture(t, nullptr, d.px.data(), d.w * 4);
                    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
                    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
                    id = (ImTextureID)(intptr_t)t;
                }
            }
            auto old = g_gameIconTextures.find(d.path);
            if (old != g_gameIconTextures.end()) { if (old->second) SDL_DestroyTexture((SDL_Texture*)(intptr_t)old->second); old->second = id; }
            else g_gameIconTextures.emplace(d.path, id);   // id = 0 (ảnh hỏng): nhớ để không thử lại mãi
            std::lock_guard<std::mutex> lk(mu);
            pending.erase(d.path);
        }
    }
};
static IconLoader* g_iconLoader = new IconLoader();   // cố ý không giải phóng (luồng nền chạy tới khi thoát app)
#endif
#ifdef FBA_IOS
// ---- duyệt thư mục con trong roms (bản iPhone)
static std::map<std::string, std::string> g_zipIndex;   // zip nằm trong thư mục con: tên chữ thường -> đường dẫn
static std::string g_browse;                            // thư mục đang xem, tương đối từ roms ("" = gốc)
static bool g_browseChanged = false;                    // vừa đổi thư mục: danh sách cuộn về đầu
static int g_sortMode = 0, g_filterMode = 0;            // sắp xếp / lọc (lưu trong cấu hình)

/** Xoá mọi liên kết tượng trưng trong thư mục roms gốc (app đặt tạm để chơi game ở thư mục con). */
static void clearRootLinks() {
    for (auto& n : listDir(A.paths.romDir)) {
        std::string p = joinPath(A.paths.romDir, n);
        if (isSymlinkPath(p)) ::unlink(p.c_str());
    }
}
/** Lõi / RomData / tải ROM đều tìm zip ngay trong thư mục roms gốc: zip nằm ở thư mục con thì đặt liên kết tạm ở gốc trỏ tới nó. */
static void linkIntoRoot(const std::string& name, const std::string& target) {
    std::string at = joinPath(A.paths.romDir, name);
    if (target.empty() || fileExists(at)) return;
    char abs[PATH_MAX];
    if (!::realpath(target.c_str(), abs)) return;   // đích phải tồn tại; liên kết luôn trỏ đường dẫn tuyệt đối
    ::unlink(at.c_str());                           // dọn liên kết hỏng còn sót (fileExists coi là không có)
    ::symlink(abs, at.c_str());
}
static void ensureRootZip(const std::string& name) {   // name: "kof98.zip"
    auto it = g_zipIndex.find(lower(name));
    if (it != g_zipIndex.end()) linkIntoRoot(name, it->second);
}
/** Game arcade (zip): đảm bảo zip của nó, game gốc và BIOS thấy được từ thư mục roms gốc. */
static void ensureRootLinks(const RomEntry& r) {
    if (g_zipIndex.empty() || r.pak || r.sys != SYS_ARCADE) return;
    if (!r.dir.empty()) linkIntoRoot(r.set + ".zip", r.file);
    if (A.db.has(r.set)) { for (auto& n : neededZips(A.db, r.set)) ensureRootZip(n + ".zip"); }
    else if (!r.dir.empty()) {   // bản hack / zip đổi tên: game gốc thường nằm cùng thư mục
        std::string dir = r.file.substr(0, r.file.find_last_of('/'));
        for (auto& n : listDir(dir)) if (endsWithI(n, ".zip")) linkIntoRoot(n, joinPath(dir, n));
    }
}
static void ensureRootLinksFor(const std::string& game) {   // vào phòng: chỉ biết tên game
    if (g_zipIndex.empty()) return;
    ensureRootZip(game + ".zip");
    if (A.db.has(game)) for (auto& n : neededZips(A.db, game)) ensureRootZip(n + ".zip");
}
/** Máy đã có zip này chưa (ở thư mục roms gốc hoặc thư mục con). */
static bool romOwned(const std::string& game) {
    return fileExists(joinPath(A.paths.romDir, game + ".zip")) || g_zipIndex.count(lower(game + ".zip")) > 0;
}
#else
static bool romOwned(const std::string& game) { return fileExists(joinPath(A.paths.romDir, game + ".zip")); }
#endif

static void rescan() {
    ++g_romRev;
#ifdef FBA_IOS
    clearRootLinks();
    g_zipIndex.clear();
    A.folders.clear();
    A.roms = scanRomsTree(A.paths.romDir, A.db, &A.folders, &g_zipIndex);
    if (!g_browse.empty() && std::find(A.folders.begin(), A.folders.end(), g_browse) == A.folders.end()) g_browse.clear();   // thư mục đã bị xoá
#else
    A.roms = scanRoms(A.paths.romDir, A.db);
#endif
#ifdef FBA_IOS
    for (auto& entry : g_gameIconTextures)
        if (entry.second) SDL_DestroyTexture((SDL_Texture*)(intptr_t)entry.second);
    g_gameIconTextures.clear();
    g_gameIcons.clear();
    for (const char* folder : {".info/icon", ".info/icons", "icon", "icons", "Icon", "Icons"}) {
        std::string dir = joinPath(A.paths.romDir, folder);
        for (const auto& name : listDir(dir)) {
            if (!(endsWithI(name, ".png") || endsWithI(name, ".jpg") || endsWithI(name, ".jpeg") ||
                  endsWithI(name, ".bmp") || endsWithI(name, ".gif"))) continue;
            std::string path = joinPath(dir, name);
            if (!isDir(path)) g_gameIcons.emplace(lower(stemOf(name)), path);
        }
    }
#endif
}

static void pickFolder() {
#ifdef _WIN32
    BROWSEINFOW bi{};
    bi.lpszTitle = L"Chọn thư mục chứa ROM (.zip)";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t buf[MAX_PATH];
    if (SHGetPathFromIDListW(pidl, buf)) {
        int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
        std::string s(n - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, buf, -1, &s[0], n, nullptr, nullptr);
        A.paths.romDir = s;
        A.cfg.set("rom_dir", s); A.cfg.save();
        rescan();
    }
    CoTaskMemFree(pidl);
#else
    toast("Bản Linux: sửa rom_dir trong fbapc.ini");
#endif
}

static void openDriveDownload(const std::string& name) {
    std::string g = lower(trim(name));
    if (endsWithI(g, ".zip")) g = g.substr(0, g.size() - 4);
    if (g.empty()) return;
    auto miss = missingZips(A.db, A.paths.romDir, g);
    if (miss.empty()) toast("Đã có " + g + ".zip (và đủ file đi kèm)");
    else fetchThen(miss, false, [g] { toast("Đã tải xong " + g + ".zip"); });
}

#include "ui_social.inc"
static void patchNotesBody(const char* extra);
#include "ui_game.inc"

/** Thanh tiêu đề xanh chuyển màu, bo 2 góc dưới (buildHeader bên Android). Trả về true khi bấm nút quay lại. */
static bool header(const char* title, bool back, const std::function<void()>& right) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = 70;
    ui::shadow(dl, p, ImVec2(p.x + w, p.y + h), 22, 2);
    ui::gradient(dl, p, ImVec2(p.x + w, p.y + h), ui::HEAD, ui::HEAD2, 22, ImDrawFlags_RoundCornersBottom, true);
    bool pressed = false;
    ImGui::SetCursorScreenPos(ImVec2(p.x + 14, p.y + 13));
    if (back) { pressed = ui::headButton("##back", ui::icon("ui/back.png"), "Quay lại", 42); ImGui::SameLine(0, 10); }
#ifdef FBA_IOS
    bool compactLibrary = !back && !strcmp(title, APP_NAME) && w < 430;
    if (!compactLibrary)
#endif
    if (auto lg = ui::icon("ui/logo.png")) { ImGui::Image(lg, ImVec2(44, 44)); ImGui::SameLine(0, 12); }
#ifdef FBA_IOS
    ImGui::PushFont(compactLibrary ? ui::fontSmall() : ui::fontBig());
#else
    ImGui::PushFont(ui::fontBig());
#endif
    ImVec2 tp = ImGui::GetCursorScreenPos();
    float th = ImGui::GetTextLineHeight();
    tp.y = p.y + (h - th) * .5f;
    dl->AddText(ImVec2(tp.x + 1, tp.y + 1.5f), IM_COL32(0, 0, 0, 55), title);
    dl->AddText(tp, IM_COL32_WHITE, title);
    ImGui::PopFont();
    // nút bên phải
    ImGui::SetCursorScreenPos(ImVec2(p.x + w - 14, p.y + 13));
    if (right) right();
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + 14));
    ImGui::Dummy(ImVec2(0, 0));
    return pressed;
}

/** Đặt con trỏ để vẽ n nút tròn sát phải (gọi trong right()). */
static void rightButtons(int n, float sz = 42, float gap = 8) {
    ImVec2 c = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(c.x - n * sz - (n - 1) * gap, c.y));
}

static void enterBody() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20, 4));
    ImGui::BeginChild("body", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
}
static void leaveBody() { ImGui::EndChild(); }

// ---- thẻ game
static void gameIcon(ImDrawList* dl, ImVec2 p, float s, const RomEntry& rom) {
    dl->AddRectFilled(p, ImVec2(p.x + s, p.y + s), ui::col(ui::SURFACE), 12);
    ImTextureID ic = 0;
#ifdef FBA_IOS
    auto image = g_gameIcons.find(lower(rom.set));
    if (image == g_gameIcons.end() && !rom.pak) {
        const GameMeta* meta = A.db.get(rom.set);
        if (meta && !meta->parent.empty()) image = g_gameIcons.find(lower(meta->parent));
    }
    if (image != g_gameIcons.end()) {
        auto cached = g_gameIconTextures.find(image->second);
        if (cached == g_gameIconTextures.end()) g_iconLoader->request(image->second);   // nạp nền; tạm hiện icon mặc định
        else ic = cached->second;
    }
    if (!ic) ic = ui::icon(rom.pak ? "ui/openbor_icon.png" : rom.sys == SYS_PS1 ? "ui/ps1_icon.png"
                           : rom.sys != SYS_ARCADE ? "ui/console_icon.png" : "ui/arcade_joystick.png");
#else
    ic = ui::icon("ui/default_icon.png");
#endif
    if (ic) dl->AddImage(ic, ImVec2(p.x + 3, p.y + 3), ImVec2(p.x + s - 3, p.y + s - 3));
}

/** Chữ thường + bỏ dấu tiếng Việt: gõ "tam quoc" vẫn tìm ra "Tam Quốc Chí". */
static std::string foldVi(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp = c; int n = 1;
        if (c >= 0xC0 && c < 0xE0 && i + 1 < s.size()) { cp = ((c & 0x1F) << 6) | ((unsigned char)s[i + 1] & 0x3F); n = 2; }
        else if (c >= 0xE0 && c < 0xF0 && i + 2 < s.size()) { cp = ((c & 0x0F) << 12) | (((unsigned char)s[i + 1] & 0x3F) << 6) | ((unsigned char)s[i + 2] & 0x3F); n = 3; }
        char b = 0;
        auto in = [&](uint32_t lo, uint32_t hi) { return cp >= lo && cp <= hi; };
        if (cp < 0x80) b = (char)std::tolower((int)cp);
        else if (in(0xC0, 0xC5) || in(0xE0, 0xE5) || in(0x100, 0x103) || in(0x1EA0, 0x1EB7)) b = 'a';
        else if (in(0xC8, 0xCB) || in(0xE8, 0xEB) || in(0x1EB8, 0x1EC7)) b = 'e';
        else if (in(0xCC, 0xCD) || in(0xEC, 0xED) || in(0x128, 0x129) || in(0x1EC8, 0x1ECB)) b = 'i';
        else if (in(0xD2, 0xD6) || in(0xF2, 0xF6) || in(0x1A0, 0x1A1) || in(0x1ECC, 0x1EE3)) b = 'o';
        else if (in(0xD9, 0xDA) || in(0xF9, 0xFA) || in(0x168, 0x169) || in(0x1AF, 0x1B0) || in(0x1EE4, 0x1EF1)) b = 'u';
        else if (cp == 0xDD || cp == 0xFD || in(0x1EF2, 0x1EF9)) b = 'y';
        else if (cp == 0x110 || cp == 0x111) b = 'd';
        if (b) out += b; else out.append(s, i, n);
        i += n;
    }
    return out;
}

static std::vector<int> g_romIdx;      // chỉ số game khớp ô tìm kiếm (tính lại khi đổi chữ tìm / danh sách)
static std::string g_romIdxKey;

/** Lưới thẻ game (cardHolder bên Android). Trả về true khi bấm nút hành động. dbl = bấm đúp vào thẻ. */
#ifdef FBA_IOS
// ---- lọc / sắp xếp / thư mục con của danh sách game (bản iPhone)
struct FolderRow { std::string name, rel; int count; };
static std::vector<FolderRow> g_folderRows;   // thư mục con của thư mục đang xem
static int g_catCount[7];                     // số game theo loại (toàn thư viện)
static const char* const kCatName[7] = {"Tất cả", "Arcade", "Hack / đổi tên", "OpenBOR", "NES", "SNES", "PS1"};
static const char* const kSortName[5] = {"Tên A→Z", "Tên Z→A", "Mới nhất", "Cũ nhất", "Dung lượng"};
/** Loại game để lọc: 1 Arcade (FBNeo), 2 hack / zip đổi tên, 3 OpenBOR, 4 NES, 5 SNES, 6 PS1. */
static int romCategory(const RomEntry& r) { return r.pak ? 3 : r.sys == SYS_NES ? 4 : r.sys == SYS_SNES ? 5 : r.sys == SYS_PS1 ? 6 : r.known ? 1 : 2; }
static std::string parentRel(const std::string& rel) { size_t k = rel.find_last_of('/'); return k == std::string::npos ? std::string() : rel.substr(0, k); }
static std::string lastRel(const std::string& rel) { size_t k = rel.find_last_of('/'); return k == std::string::npos ? rel : rel.substr(k + 1); }
static void libPrefsLoad() {
    static bool loaded = false;
    if (loaded) return;
    loaded = true;
    g_sortMode = std::max(0, std::min(4, atoi(A.cfg.get("lib_sort", "0").c_str())));
    g_filterMode = std::max(0, std::min(6, atoi(A.cfg.get("lib_filter", "0").c_str())));
}
static void libPrefsSave() { A.cfg.set("lib_sort", std::to_string(g_sortMode)); A.cfg.set("lib_filter", std::to_string(g_filterMode)); A.cfg.save(); }
static void browseTo(const std::string& rel) { g_browse = rel; g_browseChanged = true; }

/** Dựng lại danh sách hiển thị (chỉ khi đổi chữ tìm / thư mục / lọc / sắp xếp / danh sách): game + thư mục con của thư mục đang xem. */
static void refreshRomView(const char* id) {
    libPrefsLoad();
    const bool lib = !strcmp(id, "lib");
    std::string key = std::string(id) + "|" + std::to_string(g_romRev) + "|" + std::to_string(A.roms.size()) + "|" + A.search + "|" + g_browse +
                      "|" + std::to_string(g_sortMode) + "|" + std::to_string(g_filterMode);
    if (key == g_romIdxKey) return;
    g_romIdxKey = key;
    g_romIdx.clear();
    g_folderRows.clear();
    for (int& c : g_catCount) c = 0;
    for (auto& r : A.roms) { ++g_catCount[0]; ++g_catCount[romCategory(r)]; }
    std::string q = foldVi(A.search);
    while (!q.empty() && q.back() == ' ') q.pop_back();
    const int cat = lib ? g_filterMode : 0;
    const bool browsing = lib && q.empty();   // đang tìm chữ => tìm trong mọi thư mục (danh sách phẳng)
    std::map<std::string, int> sub;           // thư mục con trực tiếp -> số game (đã lọc)
    for (size_t i = 0; i < A.roms.size(); ++i) {
        auto& r = A.roms[i];
        if (r.solo() && !strcmp(id, "create")) continue;   // OpenBOR / NES / SNES chưa chơi online được
        if (cat && romCategory(r) != cat) continue;
        if (!q.empty() && foldVi(r.title).find(q) == std::string::npos && foldVi(r.set).find(q) == std::string::npos &&
            foldVi(baseName(r.file)).find(q) == std::string::npos && foldVi(r.dir).find(q) == std::string::npos) continue;
        if (!browsing) { g_romIdx.push_back((int)i); continue; }
        if (r.dir == g_browse) { g_romIdx.push_back((int)i); continue; }
        std::string rest;
        if (g_browse.empty()) rest = r.dir;
        else if (startsWith(r.dir, g_browse + "/")) rest = r.dir.substr(g_browse.size() + 1);
        else continue;
        size_t k = rest.find('/');
        ++sub[g_browse.empty() ? rest.substr(0, k) : g_browse + "/" + rest.substr(0, k)];
    }
    if (browsing)
        for (auto& f : A.folders) {
            if (parentRel(f) != g_browse) continue;
            int n = sub.count(f) ? sub[f] : 0;
            if (cat && n == 0) continue;   // đang lọc: chỉ giữ thư mục có game khớp
            g_folderRows.push_back({lastRel(f), f, n});
        }
    auto nameKey = [](const RomEntry& r) { return lower(baseName(r.file)); };
    std::stable_sort(g_romIdx.begin(), g_romIdx.end(), [&](int x, int y) {
        const RomEntry& a = A.roms[x]; const RomEntry& b = A.roms[y];
        switch (g_sortMode) {
            case 1: return nameKey(a) > nameKey(b);
            case 2: if (a.mtime != b.mtime) return a.mtime > b.mtime; break;
            case 3: if (a.mtime != b.mtime) return a.mtime < b.mtime; break;
            case 4: if (a.size != b.size) return a.size > b.size; break;
            default: break;
        }
        return nameKey(a) < nameKey(b);
    });
    std::stable_sort(g_folderRows.begin(), g_folderRows.end(), [](const FolderRow& a, const FolderRow& b) { return lower(a.name) < lower(b.name); });
}

/** Khung thẻ một hàng danh sách (game / thư mục). Trả về true khi được bấm (không phải vuốt). */
static bool listCard(ImDrawList* draw, ImVec2& p, ImVec2& end) {
    p = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x;
    end = ImVec2(p.x + width, p.y + 64);
    bool click = ImGui::InvisibleButton("##game", ImVec2(width, 64));
    bool lit = ImGui::IsItemActive() && !g_touchScrolling;   // chỉ sáng lúc đang bấm (cảm ứng không có "rê chuột")
    draw->AddRectFilled(p, end, ui::col(lit ? ui::SURFACE : ui::BG), 14);
    draw->AddRect(p, end, ui::col(ui::LINE), 14);
    return click && ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 64.f;
}
#endif

static bool romGrid(const char* id, const char* action, RomEntry* picked, bool* infoClicked) {
    bool chosen = false;
#ifdef FBA_IOS
    g_iconLoader->pump(3);   // tạo texture icon đã giải mã xong (nền), tối đa 3 ảnh / khung hình
#endif
#ifdef FBA_IOS
    refreshRomView(id);
#else
    {   // lọc theo chữ tìm: chỉ tính lại khi đổi chữ / danh sách (không làm mỗi khung hình)
        std::string key = std::string(id) + "|" + std::to_string(g_romRev) + "|" + std::to_string(A.roms.size()) + "|" + A.search;
        if (key != g_romIdxKey) {
            g_romIdxKey = key;
            g_romIdx.clear();
            std::string q = foldVi(A.search);
            while (!q.empty() && q.back() == ' ') q.pop_back();
            for (size_t i = 0; i < A.roms.size(); ++i) {
                auto& r = A.roms[i];
                if (r.solo() && !strcmp(id, "create")) continue;   // OpenBOR / NES / SNES chưa chơi online được
                if (q.empty() || foldVi(r.title).find(q) != std::string::npos || foldVi(r.set).find(q) != std::string::npos ||
                    foldVi(baseName(r.file)).find(q) != std::string::npos) g_romIdx.push_back((int)i);
            }
        }
    }
#endif
    const std::vector<int>& idx = g_romIdx;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 6));
    ImGui::BeginChild(id, ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
#ifdef FBA_IOS
    if (idx.empty() && g_folderRows.empty()) {
        ImGui::Dummy(ImVec2(0, 20));
        if (A.roms.empty())
            ui::subText("Chưa có game. Chép file .zip / .pak / .nes / .sfc / đĩa PS1 (.cue + .bin, .chd, .pbp) vào Tệp → Trên iPhone → iFba Online → roms (thư mục con cũng được), rồi bấm làm mới.");
        else if (A.search[0]) ui::subText("Không có game nào khớp \"%s\".", A.search);
        else if (g_filterMode && !strcmp(id, "lib")) ui::subText("Không có game nào khớp bộ lọc \"%s\" ở đây.", kCatName[g_filterMode]);
        else ui::subText("Thư mục này chưa có game.");
    }
#else
    if (idx.empty()) {
        ImGui::Dummy(ImVec2(0, 20));
        ui::subText(A.roms.empty() ? "Chưa có game. Vào Tệp → Chọn thư mục ROM… (thư mục chứa file .zip / game OpenBOR .pak / ROM NES, SNES / đĩa PS1), hoặc tải ROM từ Drive."
                                   : "Không có game nào khớp \"%s\".", A.search);
    }
#endif
#ifdef FBA_IOS
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 8));
    if (g_browseChanged && !strcmp(id, "lib")) { ImGui::SetScrollY(0); g_browseChanged = false; }
    const bool lib = !strcmp(id, "lib");
    const bool hasUp = lib && !g_browse.empty() && !A.search[0];
    const int nUp = hasUp ? 1 : 0, nFolders = (int)g_folderRows.size(), nRoms = (int)idx.size();
    ImGuiListClipper list;
    const float rowHeight = 72;
    list.Begin(nUp + nFolders + nRoms, rowHeight);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    auto drawFolder = [&](ImVec2 p, bool back) {
        ImVec2 c(p.x + 32, p.y + 32);
        if (back) {
            draw->AddCircleFilled(c, 20, ui::col(ui::SURFACE));
            draw->AddText(ImVec2(c.x - 4, c.y - 11), ui::col(ui::HEAD), "‹");
        } else {   // thư mục vẽ tay (không phụ thuộc file ảnh)
            draw->AddRectFilled(ImVec2(p.x + 12, p.y + 16), ImVec2(p.x + 30, p.y + 26), ui::col(0xFFAD66), 4);
            draw->AddRectFilled(ImVec2(p.x + 12, p.y + 21), ImVec2(p.x + 52, p.y + 47), ui::col(0xFFC58F), 6);
        }
    };
    auto drawTexts = [&](ImVec2 p, ImVec2 end, const std::string& title, const std::string& subtitle) {
        float tx = p.x + 64;
        draw->PushClipRect(ImVec2(tx, p.y + 4), ImVec2(end.x - 24, end.y - 4), true);
        ImGui::RenderTextEllipsis(draw, ImVec2(tx, p.y + 10), ImVec2(end.x - 24, p.y + 32), end.x - 24, end.x - 24, title.c_str(), nullptr, nullptr);
        ImGui::PushFont(ui::fontSmall());
        ImGui::PushStyleColor(ImGuiCol_Text, ui::vcol(ui::SUB));
        ImGui::RenderTextEllipsis(draw, ImVec2(tx, p.y + 36), ImVec2(end.x - 24, end.y - 4), end.x - 24, end.x - 24, subtitle.c_str(), nullptr, nullptr);
        ImGui::PopStyleColor();
        ImGui::PopFont();
        draw->PopClipRect();
    };
    while (list.Step()) {
        for (int k = list.DisplayStart; k < list.DisplayEnd; ++k) {
            ImVec2 p, end;
            if (k < nUp) {   // lên thư mục cha
                ImGui::PushID("##up");
                bool click = listCard(draw, p, end);
                drawFolder(p, true);
                std::string up = parentRel(g_browse);
                drawTexts(p, end, "Quay lại", up.empty() ? "roms" : "roms/" + up);
                if (click) browseTo(up);
                ImGui::PopID();
                continue;
            }
            if (k < nUp + nFolders) {   // thư mục con
                const FolderRow& f = g_folderRows[k - nUp];
                ImGui::PushID(("D" + f.rel).c_str());
                bool click = listCard(draw, p, end);
                drawFolder(p, false);
                drawTexts(p, end, f.name, f.count > 0 ? std::to_string(f.count) + " game" : "Trống");
                draw->AddText(ImVec2(end.x - 18, p.y + 20), ui::col(ui::HEAD), "›");
                if (click) browseTo(f.rel);
                ImGui::PopID();
                continue;
            }
            const auto& r = A.roms[idx[k - nUp - nFolders]];
            ImGui::PushID(r.file.c_str());
            bool click = listCard(draw, p, end);
            gameIcon(draw, ImVec2(p.x + 10, p.y + 10), 44, r);
            std::string subtitle = r.pak ? "OpenBOR · Chơi một mình" : r.sys == SYS_NES ? "NES · Chơi một mình"
                                 : r.sys == SYS_SNES ? "SNES · Chơi một mình" : r.sys == SYS_PS1 ? "PS1 · Chơi một mình" : r.title;
            if (!r.dir.empty() && (!lib || A.search[0])) subtitle += "  ·  " + r.dir;   // danh sách phẳng: cho biết game nằm ở đâu
            drawTexts(p, end, baseName(r.file), subtitle);
            draw->AddText(ImVec2(end.x - 18, p.y + 20), ui::col(ui::HEAD), "›");
            if (click) {
                *picked = r;
                if (infoClicked) *infoClicked = true;
                chosen = true;
            }
            ImGui::PopID();
        }
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
    return chosen;
#else
    float avail = ImGui::GetContentRegionAvail().x;
    const float gap = 14, cardH = 74;
    int cols = std::max(1, (int)((avail + gap) / (420 + gap)));
    float cw = (avail - gap * (cols - 1)) / cols;
    int rows = ((int)idx.size() + cols - 1) / cols;
    ImGuiListClipper clip;
    clip.Begin(rows, cardH + gap);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    while (clip.Step()) {
        for (int row = clip.DisplayStart; row < clip.DisplayEnd; ++row) {
            ImVec2 rs = ImGui::GetCursorScreenPos();
            for (int c = 0; c < cols; ++c) {
                int k = row * cols + c;
                if (k >= (int)idx.size()) break;
                auto& r = A.roms[idx[k]];
                ImGui::SetCursorScreenPos(ImVec2(rs.x + c * (cw + gap), rs.y));
                ImGui::PushID(idx[k]);
                ImVec2 p = ImGui::GetCursorScreenPos();
                ImVec2 e(p.x + cw, p.y + cardH);
                ImGui::SetNextItemAllowOverlap();
                bool click = ImGui::InvisibleButton("##card", ImVec2(cw, cardH));
                bool hov = ImGui::IsItemHovered();
                bool dbl = hov && ImGui::IsMouseDoubleClicked(0);
                ui::shadow(dl, p, e, 14);
                dl->AddRectFilled(p, e, ui::col(hov ? 0xF7FBFE : ui::BG), 14);
                dl->AddRect(p, e, ui::col(hov ? ui::SEA : ui::LINE), 14, 0, hov ? 1.6f : 1.1f);
                gameIcon(dl, ImVec2(p.x + 12, p.y + 13), 48, r);
                float bw = ImGui::CalcTextSize(action).x + 36;
                float tx = p.x + 74, tw = cw - 74 - bw - 22;
                dl->PushClipRect(ImVec2(tx, p.y), ImVec2(tx + tw, e.y), true);
                dl->AddText(ImVec2(tx, p.y + 13), ui::col(ui::TEXT), r.title.c_str());
                const GameMeta* m = A.db.get(r.set);
                std::string sub = r.set + (r.pak ? ".pak  ·  OpenBOR" : ".zip");
                if (m && !m->year.empty()) sub += "  ·  " + m->year;
                if (m && !m->company.empty()) sub += "  ·  " + m->company;
                if (!r.known) sub += "  ·  hack / đổi tên";
                ImGui::PushFont(ui::fontSmall());
                dl->AddText(ImVec2(tx, p.y + 41), ui::col(r.known ? ui::SUB : 0xC77A2E), sub.c_str());
                ImGui::PopFont();
                dl->PopClipRect();
                // nút cam bên phải
                ImVec2 keep = ImGui::GetCursorScreenPos();
                ImGui::SetCursorScreenPos(ImVec2(e.x - bw - 14, p.y + (cardH - 36) * .5f));
                if (ui::orange(action, ImVec2(bw, 36))) { *picked = r; chosen = true; }
                ImGui::SetCursorScreenPos(keep);
                if (!chosen && (click || dbl) && infoClicked) {
                    *picked = r;
                    if (dbl) { chosen = true; *infoClicked = false; } else *infoClicked = true;
                }
                if (hov && !r.known) ImGui::SetTooltip("Không có trong danh sách FBNeo (bản hack / đổi tên)");
                ImGui::PopID();
            }
            ImGui::SetCursorScreenPos(rs);
            ImGui::Dummy(ImVec2(avail, cardH + gap - ImGui::GetStyle().ItemSpacing.y));
        }
    }
    ImGui::EndChild();
    return chosen;
#endif
}

// ---- bản vá IPS (giống FBNeo): <thư mục game>/.ips/<game>/ hoặc ips/<game>/ — file .dat mô tả + file .ips
struct IpsItem { std::string file, desc; };
static std::vector<std::string> ipsDirs(const std::string& set) {
    return {joinPath(joinPath(A.paths.romDir, ".ips"), set), joinPath(joinPath(A.paths.romDir, "ips"), set)};
}
static std::vector<IpsItem> ipsList(const std::string& set) {
    std::vector<IpsItem> out;
    std::set<std::string> seen;
    for (auto& d : ipsDirs(set))
        for (auto& n : listDir(d)) {
            if (!endsWithI(n, ".dat") || !seen.insert(lower(n)).second) continue;
            // mô tả: dòng đầu mục [en_US], không có thì [zh_CN], cuối cùng là tên file
            std::string desc, cur, en, zh;
            for (auto& l : split(readFile(joinPath(d, n)), '\n')) {
                std::string t = trim(l);
                if (startsWith(t, "[")) { cur = t.substr(1, t.find(']') - 1); continue; }
                if (t.empty()) continue;
                if (cur == "en_US" && en.empty()) en = t;
                if (cur == "zh_CN" && zh.empty()) zh = t;
            }
            desc = !en.empty() ? en : !zh.empty() ? zh : n.substr(0, n.size() - 4);
            out.push_back({n, desc});
        }
    std::sort(out.begin(), out.end(), [](const IpsItem& a, const IpsItem& b) { return lower(a.file) < lower(b.file); });
    return out;
}
static std::set<std::string> g_ipsSel;

static std::string g_drvSet;
static bool g_drvOpen = false, g_drvLoading = false;
static std::vector<RomMatch::Candidate> g_drvList;

/** Công cụ tự sửa: liệt kê các driver FBNeo giống zip nhất để chọn thử (driverPicker bên Android). */
static void uiDriverPicker() {
    if (g_drvOpen) { ImGui::OpenPopup("Chọn driver khác"); g_drvOpen = false; }
#ifdef FBA_IOS
    fitWindowSize(ImVec2(std::min(620.f, ImGui::GetIO().DisplaySize.x - 20), std::min(560.f, ImGui::GetIO().DisplaySize.y - 24)));
#else
    fitWindowSize(ImVec2(620, 560));
#endif
    if (!ImGui::BeginPopupModal("Chọn driver khác", nullptr, ImGuiWindowFlags_NoResize)) return;
    if (g_drvLoading) {
        ui::subText("Đang so sánh %s.zip với các game FBNeo…", g_drvSet.c_str());
        static int frames = 0;
        if (++frames > 2) { frames = 0; g_drvList = RomMatch::candidates(A.paths.romDir, g_drvSet, 12); g_drvLoading = false; }
    } else {
        ui::subText("Chọn driver để thử. App sẽ nhớ lựa chọn này cho %s.zip.", g_drvSet.c_str());
        ImGui::BeginChild("dl", ImVec2(0, -50));
        std::string pinned = RomMatch::pinnedDriver(A.paths.romDir, g_drvSet);
        if (ui::pill(pinned.empty() ? "✓ Tự động (để app tự chọn) — đang dùng" : ("Tự động (bỏ lựa chọn \"" + pinned + "\")").c_str(), ui::SURFACE2, ui::HEAD, ImVec2(-6, 40))) {
            RomMatch::unpin(A.paths.romDir, g_drvSet); toast("Đã chuyển về tự động"); ImGui::CloseCurrentPopup();
        }
        if (g_drvList.empty()) ui::subText("Không có game FBNeo nào có file giống %s.zip.", g_drvSet.c_str());
        for (size_t i = 0; i < g_drvList.size(); ++i) {
            auto& c = g_drvList[i];
            ImGui::PushID((int)i);
            ui::beginCard("dc", ImVec2(-6, 0), ui::BG, ui::LINE, 10);
            ui::textCol(c.missing ? ui::SUB : ui::TEXT, "%s — %s%s", c.drv.c_str(), c.full.c_str(), c.drv == pinned ? "  (đang dùng)" : "");
            std::string sub = "Khớp " + std::to_string(c.crc) + " file";
            if (c.changed) sub += " · " + std::to_string(c.changed) + " file đã sửa";
            if (c.fromParent) sub += " · " + std::to_string(c.fromParent) + " file lấy từ zip gốc";
            if (c.missing) sub += " · THIẾU " + std::to_string(c.missing) + " file";
            ImGui::PushFont(ui::fontSmall()); ui::textCol(c.missing ? ui::WARN : ui::SUB, "%s", sub.c_str()); ImGui::PopFont();
            if (!c.missing && ui::orange("Dùng driver này", ImVec2(170, 32))) {
                RomMatch::pin(A.paths.romDir, g_drvSet, c.dat);
                toast("Đã chọn driver " + c.drv + ". Bấm Chơi để thử.");
                ImGui::CloseCurrentPopup();
            }
            ui::endCard();
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    if (ui::soft("Đóng", ImVec2(-1, 40))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

/** Bảng thông tin game (showInfo bên Android). */
#ifdef FBA_IOS
static void gameLogButton(const RomEntry& r) {
    static std::string log;
    if (ui::soft("Xem log", ImVec2(ImGui::GetContentRegionAvail().x, 38))) {
        log = readFile(joinPath(A.paths.saves, loadLogName(r)));
        ImGui::OpenPopup("Nhật ký nạp game");
    }
    ImVec2 view = ImGui::GetIO().DisplaySize;
    fitWindowSize(ImVec2(std::min(500.f, view.x - 32), std::min(360.f, view.y - 60)));
    if (ImGui::BeginPopupModal("Nhật ký nạp game", nullptr, ImGuiWindowFlags_NoResize)) {
        ImGui::TextWrapped("%s — nhật ký lần nạp gần nhất", baseName(r.file).c_str());
        ImGui::BeginChild("logText", ImVec2(0, -48), ImGuiChildFlags_Borders);
        if (log.empty()) ImGui::TextWrapped("Chưa có nhật ký cho game này. Bấm Chơi để nạp game trước.");
        else { ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(log.c_str()); ImGui::PopTextWrapPos(); }
        ImGui::EndChild();
        if (ui::soft("Đóng log", ImVec2(ImGui::GetContentRegionAvail().x, 38))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

// ---- xoá game khỏi máy (thẻ thông tin game)
/** Thêm [name] (tên file đi kèm, không phân biệt hoa thường) trong cùng thư mục với [file] vào danh sách xoá. */
static std::string addCompanion(const std::string& file, const std::string& name, std::vector<std::string>& out, std::set<std::string>& seen) {
    size_t k = file.find_last_of('/');
    std::string dir = k == std::string::npos ? std::string(".") : file.substr(0, k);
    size_t b = name.find_last_of("/\\");
    std::string base = lower(b == std::string::npos ? name : name.substr(b + 1));
    for (auto& n : listDir(dir))
        if (lower(n) == base) {
            std::string p = joinPath(dir, n);
            if (seen.insert(p).second) { out.push_back(p); return p; }
            return std::string();
        }
    return std::string();
}
/** File thuộc về game: file chính + đĩa PS1 đi kèm (.cue -> .bin, .m3u -> các đĩa, .ccd -> .img/.sub) + bản giải nén trong bộ nhớ đệm. */
static void collectRomFiles(const std::string& file, std::vector<std::string>& out, std::set<std::string>& seen, int depth = 0) {
    if (seen.insert(file).second) out.push_back(file);
    if (depth > 2) return;
    auto lines = [&](const std::string& path) {
        std::vector<std::string> v; std::string t = readFile(path), cur;
        for (char c : t) { if (c == '\n' || c == '\r') { if (!cur.empty()) v.push_back(cur); cur.clear(); } else cur += c; }
        if (!cur.empty()) v.push_back(cur);
        return v;
    };
    if (endsWithI(file, ".cue")) {
        for (auto& l : lines(file)) {
            size_t a = l.find_first_not_of(" \t");
            if (a == std::string::npos || lower(l.substr(a, 4)) != "file") continue;
            size_t q1 = l.find('"');
            std::string name;
            if (q1 != std::string::npos) { size_t q2 = l.find('"', q1 + 1); if (q2 != std::string::npos) name = l.substr(q1 + 1, q2 - q1 - 1); }
            else { size_t s1 = l.find_first_not_of(" \t", a + 4), s2 = l.find_first_of(" \t", s1 == std::string::npos ? l.size() : s1); if (s1 != std::string::npos) name = l.substr(s1, s2 == std::string::npos ? std::string::npos : s2 - s1); }
            if (!name.empty()) addCompanion(file, name, out, seen);
        }
    } else if (endsWithI(file, ".m3u")) {
        for (auto& l : lines(file)) {
            if (l[0] == '#') continue;
            std::string p = addCompanion(file, l, out, seen);
            if (!p.empty() && endsWithI(p, ".cue")) collectRomFiles(p, out, seen, depth + 1);
        }
    } else if (endsWithI(file, ".ccd")) {
        std::string stem = file.substr(0, file.find_last_of('.'));
        addCompanion(file, stem + ".img", out, seen);
        addCompanion(file, stem + ".sub", out, seen);
    }
}

static std::string g_delArmed;   // game đang chờ bấm lần 2 để xoá
/** Nút "Xoá game khỏi máy" (bấm 2 lần cho chắc). Xoá file game + file đĩa đi kèm; lưu game (saves) giữ nguyên. */
static void deleteRomButton(const RomEntry& r) {
    const bool armed = g_delArmed == r.file;
    if (ui::danger(armed ? "Bấm lần nữa để xoá file game" : "Xoá game khỏi máy", ImVec2(ImGui::GetContentRegionAvail().x, 38))) {
        if (!armed) { g_delArmed = r.file; return; }
        g_delArmed.clear();
        std::vector<std::string> files; std::set<std::string> seen;
        collectRomFiles(r.file, files, seen);
        if (!r.inner.empty() && r.inner.find_last_of('.') != std::string::npos) {
            std::string ext = r.inner.substr(r.inner.find_last_of('.'));
            std::string cached = joinPath(joinPath(joinPath(A.base, "cache"), "console"), r.set + lower(ext));
            if (fileExists(cached)) files.push_back(cached);
        }
        int ok = 0, bad = 0;
        for (auto& f : files) { if (::remove(f.c_str()) == 0) ++ok; else ++bad; }
        ImGui::CloseCurrentPopup();
        rescan();
        toast(bad ? "Không xoá được " + std::to_string(bad) + " file (thư mục chỉ đọc?)" : ok > 1 ? "Đã xoá game và " + std::to_string(ok - 1) + " file đi kèm" : "Đã xoá game");
        return;
    }
    if (armed) ui::subText("Sẽ xoá \"%s\" khỏi máy. Dữ liệu lưu game (saves) vẫn giữ.", baseName(r.file).c_str());
}

/** Thẻ thông tin game OpenBOR (.pak): chơi + bản vá full nhân vật (giống thẻ .pak bên Android). */
static void uiPakInfo(const RomEntry& r) {
    static std::string checked;
    if (checked != r.set) { checked = r.set; g_savPatch.check(r.set); }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    gameIcon(dl, ImGui::GetCursorScreenPos(), 64, r);
    ImGui::Dummy(ImVec2(64, 64));
    ImGui::SameLine(0, 14);
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x);
    ImGui::PushFont(ui::fontBig()); ImGui::TextWrapped("%s", baseName(r.file).c_str()); ImGui::PopFont();
    ui::subText("%s", r.title.c_str());
    ui::subText("OpenBOR · Offline");
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::Dummy(ImVec2(0, 6));
    ui::subText("Game OpenBOR chạy bằng lõi AnyBOR (giống app Android), chơi một mình. Phím: Đánh / Nhảy / Chiêu / Đòn 2.\n"
                "Lưu nhanh (trạng thái) chỉ nạp lại được trước khi thoát app; lưu trong game (chọn nhân vật, màn) giữ bình thường.");
    ImGui::Dummy(ImVec2(0, 6));
    // ---- bản vá full nhân vật
    ui::textCol(ui::HEAD, "Bản vá full nhân vật");
    auto st = g_savPatch.state();
    bool mine = g_savPatch.game() == r.set;
    if (!mine || st == SavePatch::CHECKING) ui::subText("Đang hỏi máy chủ…");
    else if (st == SavePatch::NONE) ui::subText("Máy chủ chưa có bản vá cho game này.");
    else if (st == SavePatch::DOWNLOADING) {
        ImGui::ProgressBar(g_savPatch.progress(), ImVec2(-1, 0), "Đang tải bản vá…");
        if (ui::soft("Huỷ tải", ImVec2(120, 34))) g_savPatch.cancel();
    } else if (st == SavePatch::IDLE) ui::subText("…");
    else {
        auto h = g_savPatch.hit();
        if (!h.id.empty()) {
            ui::subText("%s%s", h.name.c_str(), h.size > 0 ? ("  (" + std::to_string((h.size + 1023) / 1024) + " KB)").c_str() : "");
            if (SavePatch::targets(A.paths.saves, r.set, false).empty())
                ui::textCol(0xC77A2E, "Chưa vá được: bấm Chơi ngay, vào game CHỌN NHÂN VẬT, thoát ra rồi vá.");
            else {
                bool p1 = SavePatch::patched(A.paths.saves, r.set, h, false), pa = SavePatch::patched(A.paths.saves, r.set, h, true);
                if (ui::blue(p1 ? "✓ Đã vá 1 core (vá lại)" : "Vá 1 core", ImVec2(ImGui::GetContentRegionAvail().x, 38))) g_savPatch.install(A.paths.saves, false);
                if (ui::blue(pa ? "✓ Đã vá full core (vá lại)" : "Vá full core", ImVec2(ImGui::GetContentRegionAvail().x, 38))) g_savPatch.install(A.paths.saves, true);
                ui::subText("Vá 1 core rồi vào game vẫn chưa full nhân vật thì dùng \"Vá full core\". File cũ giữ thành .bak.");
            }
        }
        std::string msg = g_savPatch.message();
        if (!msg.empty()) ui::textCol(st == SavePatch::ERROR ? 0xD0503A : 0x1E7A4C, "%s", msg.c_str());
        if (st == SavePatch::ERROR && h.id.empty() && ui::soft("Thử lại", ImVec2(120, 34))) g_savPatch.check(r.set);
    }
    ImGui::Dummy(ImVec2(0, 8));
    float bw = ImGui::GetContentRegionAvail().x;
    ImGui::BeginDisabled(st == SavePatch::DOWNLOADING);
    bool play = ui::orange("▶  Chơi ngay", ImVec2(bw, 42));
    ImGui::EndDisabled();
    if (play) {
        ImGui::CloseCurrentPopup();
        RomEntry x = r;
        checked.clear();
        ImGui::EndPopup();
        playOffline(x);
        return;
    }
    gameLogButton(r);
    deleteRomButton(r);
    if (ui::soft("Đóng", ImVec2(bw, 42))) { ImGui::CloseCurrentPopup(); checked.clear(); }
    ImGui::EndPopup();
}

/** Thẻ thông tin game NES / SNES: chơi ngay (một mình), nhật ký nạp. */
static void uiConsoleInfo(const RomEntry& r) {
    const bool nes = r.sys == SYS_NES;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    gameIcon(dl, ImGui::GetCursorScreenPos(), 64, r);
    ImGui::Dummy(ImVec2(64, 64));
    ImGui::SameLine(0, 14);
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x);
    ImGui::PushFont(ui::fontBig()); ImGui::TextWrapped("%s", baseName(r.file).c_str()); ImGui::PopFont();
    if (!r.inner.empty()) ui::subText("Trong zip: %s", r.inner.c_str());
    const bool ps1 = r.sys == SYS_PS1;
    ui::subText(nes ? "NES / Famicom · Offline" : ps1 ? "PlayStation 1 · Offline" : "SNES / Super Famicom · Offline");
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::Dummy(ImVec2(0, 6));
    ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x);
    if (ps1) {
        bool bios = false;
        for (auto& n : listDir(A.paths.system)) if (startsWith(lower(n), "scph") && endsWithI(n, ".bin")) bios = true;
        ui::subText("Lõi PCSX ReARMed (giống app Android), chơi một mình. Phím: Tam giác, Tròn, X, Vuông + L1 R1 L2 R2, Xu = Select.\n"
                    "Thẻ nhớ lưu ở saves/<tên game>.srm. Đĩa .cue cần các file .bin đi kèm cùng thư mục; nhiều đĩa dùng .m3u.");
        if (bios) ui::subText("BIOS: đã có BIOS thật trong thư mục system.");
        else ui::subText("BIOS: dùng BIOS giả lập. Game nào không chạy thì chép BIOS thật (scph*.bin) vào Tệp → iFba Online → system.");
    } else
    ui::subText(nes ? "Lõi fceumm (giống app Android), chơi một mình. Phím: B / A + TB / TA (bắn liên tục), Xu = Select."
                    : "Lõi snes9x (giống app Android), chơi một mình. Phím: Y X L / B A R, Xu = Select.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 8));
    float bw = ImGui::GetContentRegionAvail().x;
    if (ui::orange("▶  Chơi ngay", ImVec2(bw, 42))) {
        ImGui::CloseCurrentPopup();
        RomEntry x = r;
        ImGui::EndPopup();
        playOffline(x);
        return;
    }
    gameLogButton(r);
    deleteRomButton(r);
    if (ui::soft("Đóng", ImVec2(bw, 42))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
#endif

static void uiGameInfo() {
    if (g_infoOpen) { ImGui::OpenPopup("Thông tin game"); g_infoOpen = false; g_ipsSel.clear();
#ifdef FBA_IOS
        g_delArmed.clear();
        ensureRootLinks(g_info);
#endif
    }
#ifdef FBA_IOS
    ImVec2 view = ImGui::GetIO().DisplaySize;
    fitWindowSize(ImVec2(std::min(520.f, view.x - 20), 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(view.x - 20, view.y - 24));
#else
    fitWindowSize(ImVec2(520, 0));
#endif
    if (!ImGui::BeginPopupModal("Thông tin game", nullptr, ImGuiWindowFlags_NoResize)) return;
    auto& r = g_info;
#ifdef FBA_IOS
    if (r.pak) { uiPakInfo(r); return; }
    if (r.sys != SYS_ARCADE) { uiConsoleInfo(r); return; }
#endif
    const GameMeta* m = A.db.get(r.set);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    gameIcon(dl, ImGui::GetCursorScreenPos(), 64, r);
    ImGui::Dummy(ImVec2(64, 64));
    ImGui::SameLine(0, 14);
    ImGui::BeginGroup();
#ifdef FBA_IOS
    ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x);
    ImGui::PushFont(ui::fontBig()); ImGui::TextWrapped("%s", baseName(r.file).c_str()); ImGui::PopFont();
    ui::subText("%s", r.title.c_str());
    ImGui::PopTextWrapPos();
#else
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 400);
    ImGui::PushFont(ui::fontBig()); ui::textCol(ui::TEXT, "%s", r.title.c_str()); ImGui::PopFont();
    ImGui::PopTextWrapPos();
    ui::badge((r.set + ".zip").c_str(), ui::BLUE_BG, ui::BLUE_FG);
#endif
    if (!r.known) {
#ifndef FBA_IOS
        ImGui::SameLine();
#endif
        ui::badge("hack / đổi tên", 0xFFE9B8, 0xB07A1E);
    }
    ImGui::EndGroup();
    ImGui::Dummy(ImVec2(0, 6));
    auto row = [](const char* k, const std::string& v) {
        if (v.empty()) return;
        ui::textCol(ui::SUB, "%s", k);
#ifndef FBA_IOS
        ImGui::SameLine(120);
#endif
        ImGui::TextWrapped("%s", v.c_str());
    };
    if (m) {
        row("Năm", m->year); row("Hãng", m->company); row("Phần cứng", m->hardware);
        if (!m->parent.empty()) row("Game gốc", m->parent + ".zip" + (fileExists(joinPath(A.paths.romDir, m->parent + ".zip")) ? "  (đã có)" : "  (chưa có — tự tải khi chơi)"));
    } else {
        ui::subText("Không có trong danh sách FBNeo: bản hack / zip đổi tên. App tự so file trong zip với mọi game FBNeo để chạy đúng driver.");
        std::string pd = RomMatch::pinnedDriver(A.paths.romDir, r.set);
        if (!pd.empty()) ui::textCol(ui::HEAD, "Đang dùng driver bạn chọn: %s", pd.c_str());
        if (ui::blue("Chọn driver khác…", ImVec2(200, 36))) { ImGui::CloseCurrentPopup(); g_drvSet = r.set; g_drvOpen = true; g_drvList.clear(); g_drvLoading = true; }
    }
    ImGui::Dummy(ImVec2(0, 8));
#ifdef FBA_IOS
    float bw = ImGui::GetContentRegionAvail().x;
#else
    float bw = (ImGui::GetContentRegionAvail().x - 20) / 3;
#endif
    auto ips = ipsList(r.set);
    if (!ips.empty()) {
        ui::textCol(ui::HEAD, "Bản vá IPS (chơi một mình)");
        ImGui::BeginChild("ips", ImVec2(0, std::min(160.f, 34.f * ips.size() + 8)), ImGuiChildFlags_Borders);
        for (auto& it : ips) {
            bool on = g_ipsSel.count(it.file) > 0;
            if (ImGui::Checkbox((it.desc + "##" + it.file).c_str(), &on)) { if (on) g_ipsSel.insert(it.file); else g_ipsSel.erase(it.file); }
        }
        ImGui::EndChild();
    }
    if (ui::orange("▶  Chơi ngay", ImVec2(bw, 42))) {
        ImGui::CloseCurrentPopup();
        RomEntry x = r;
        A.game.setIps(ipsDirs(r.set), std::vector<std::string>(g_ipsSel.begin(), g_ipsSel.end()));
        ImGui::EndPopup();
        playOffline(x);
        return;
    }
#ifndef FBA_IOS
    ImGui::SameLine();
#endif
    if (ui::blue("Tạo phòng online", ImVec2(bw, 42))) {
        ImGui::CloseCurrentPopup();
        if (A.lobby.state() != Lobby::ONLINE) { A.screen = App::ONLINE; toast("Đăng nhập trước rồi tạo phòng"); }
        else { openCreateDialog(r); }
    }
#ifdef FBA_IOS
    gameLogButton(r);
    deleteRomButton(r);
#else
    ImGui::SameLine();
#endif
    if (ui::soft("Đóng", ImVec2(bw, 42))) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

/** Thanh cam CHƠI ONLINE (buildOnlineBar bên Android). */
static void onlineBar() {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = 68;
    ImVec2 e(p.x + w, p.y + h);
    bool click = ImGui::InvisibleButton("##onlinebar", ImVec2(w, h));
    bool hov = ImGui::IsItemHovered();
    ui::shadow(dl, p, e, 16, 2);
    ui::gradient(dl, p, e, hov ? 0xFFA45E : ui::ORANGE1, hov ? 0xFFC384 : ui::ORANGE2, 16);
    dl->AddCircleFilled(ImVec2(p.x + 36, p.y + h * .5f), 22, IM_COL32(255, 255, 255, 60));
    if (auto ic = ui::icon("ui/online.png")) dl->AddImage(ic, ImVec2(p.x + 22, p.y + h * .5f - 14), ImVec2(p.x + 50, p.y + h * .5f + 14));
    ImGui::PushFont(ui::fontBig());
    dl->AddText(ImVec2(p.x + 71, p.y + 9), IM_COL32(120, 50, 0, 60), "CHƠI ONLINE");
    dl->AddText(ImVec2(p.x + 70, p.y + 8), IM_COL32_WHITE, "CHƠI ONLINE");
    ImGui::PopFont();
    ImGui::PushFont(ui::fontSmall());
    dl->AddText(ImVec2(p.x + 70, p.y + 41), IM_COL32(255, 255, 255, 235), "TẠO PHÒNG · VÀO PHÒNG · CHAT · KẾT BẠN");
    ImGui::PopFont();
    ImGui::PushFont(ui::fontBig());
    dl->AddText(ImVec2(e.x - 30, p.y + h * .5f - 16), IM_COL32_WHITE, "›");
    ImGui::PopFont();
    if (A.lobby.state() == Lobby::ONLINE) {
        std::string n = "● " + A.lobby.me().name;
        ImVec2 ts = ImGui::CalcTextSize(n.c_str());
        ImVec2 a(e.x - 52 - ts.x - 20, p.y + h * .5f - ts.y * .5f - 5);
        dl->AddRectFilled(a, ImVec2(a.x + ts.x + 20, a.y + ts.y + 10), IM_COL32(255, 255, 255, 70), 14);
        dl->AddText(ImVec2(a.x + 10, a.y + 5), IM_COL32_WHITE, n.c_str());
    }
    if (click) A.screen = App::ONLINE;
}

/** Chip đếm (paintCount bên Android). */
static void countChip(const char* icon, const std::string& text) {
    if (auto ic = ui::icon(icon)) { ImGui::Image(ic, ImVec2(24, 24)); ImGui::SameLine(0, 6); }
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2);
    ui::textCol(ui::HEAD, "%s", text.c_str());
}

static void uiLibrary() {
#ifdef FBA_IOS
    header(APP_NAME, false, [] {
        rightButtons(2);
        if (ui::headButton("##rf", ui::icon("ui/refresh.png"), "Làm mới")) rescan();
        ImGui::SameLine(0, 8);
        if (ui::headButton("##mo", ui::icon("ui/more.png"), "Thêm")) ImGui::OpenPopup("libraryMore");
        if (ImGui::BeginPopup("libraryMore")) {
            if (ImGui::MenuItem("Cài đặt")) A.screen = App::SETTINGS;
            if (ImGui::MenuItem("Giới thiệu")) g_showAbout = true;
            ImGui::Separator();
            static char download[64] = "";
            ui::input("##download", "Tên ROM, vd kof98", download, sizeof download, 200);
            if (ui::blue("Tải từ Drive", ImVec2(200, 36)) && !trim(download).empty()) {
                openDriveDownload(download); download[0] = 0; ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    });
    enterBody();
    static bool searching = false;
    static bool focusSearch = false;   // vừa bấm kính lúp => chọn luôn ô tìm để bàn phím hiện ra
    static float searchProgress = 0;
    if (A.search[0]) searching = true;
    float step = ImGui::GetIO().DeltaTime / .25f;
    searchProgress = searching ? std::min(1.f, searchProgress + step) : std::max(0.f, searchProgress - step);
    float reveal = 1.f - std::pow(1.f - searchProgress, 3.f);
    float width = ImGui::GetContentRegionAvail().x;
    float onlineWidth = std::max(1.f, width - 52);
    ImVec2 start = ImGui::GetCursorScreenPos();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImGui::BeginDisabled(searching || searchProgress > 0);
    bool online = ImGui::InvisibleButton("##online", ImVec2(onlineWidth, 50));
    ImGui::EndDisabled();
    draw->PushClipRect(start, ImVec2(start.x + onlineWidth, start.y + 50), true);
    ui::gradient(draw, start, ImVec2(start.x + onlineWidth, start.y + 50), ui::ORANGE1, ui::ORANGE2, 14);
    float textX = start.x + 12 - 28 * reveal;
    ImU32 onlineText = IM_COL32(255, 255, 255, (int)(255 * (1 - reveal)));
    draw->AddText(ImVec2(textX, start.y + 7), onlineText, "CHƠI ONLINE");
    ImGui::PushFont(ui::fontSmall());
    draw->AddText(ImVec2(textX, start.y + 30), onlineText, "Tạo phòng · Vào phòng · Chat");
    ImGui::PopFont();
    draw->PopClipRect();
    if (online) A.screen = App::ONLINE;
    if (searchProgress > 0) {
        ImGui::PushClipRect(ImVec2(start.x + onlineWidth * (1 - reveal), start.y), ImVec2(start.x + onlineWidth, start.y + 50), true);
        draw->AddRectFilled(start, ImVec2(start.x + onlineWidth, start.y + 50), ui::col(ui::BG), 14);
        ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 3));
        bool hadQuery = A.search[0] != 0;
        ImGui::BeginDisabled(!searching);
        if (focusSearch && searching) { ImGui::SetKeyboardFocusHere(); focusSearch = false; }
        ui::input("##search", "Tìm game…", A.search, sizeof A.search, onlineWidth);
        ImGui::EndDisabled();
        if ((hadQuery && !A.search[0]) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { searching = false; A.search[0] = 0; }
        ImGui::PopClipRect();
    }
    ImGui::SetCursorScreenPos(ImVec2(start.x + onlineWidth + 6, start.y));
    if (ImGui::InvisibleButton("##searchToggle", ImVec2(46, 50))) { searching = !searching; if (!searching) A.search[0] = 0; else focusSearch = true; }
    ImVec2 button(start.x + onlineWidth + 6, start.y);
    draw->AddRectFilled(button, ImVec2(button.x + 46, button.y + 50), ui::col(ui::SURFACE), 14);
    ImU32 ink = ui::col(ui::HEAD);
    if (searching) {
        draw->AddLine(ImVec2(button.x + 16, button.y + 18), ImVec2(button.x + 30, button.y + 32), ink, 2);
        draw->AddLine(ImVec2(button.x + 30, button.y + 18), ImVec2(button.x + 16, button.y + 32), ink, 2);
    } else {
        draw->AddCircle(ImVec2(button.x + 21, button.y + 23), 7, ink, 0, 2);
        draw->AddLine(ImVec2(button.x + 26, button.y + 28), ImVec2(button.x + 32, button.y + 34), ink, 2);
    }
    ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + 50));
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::Dummy(ImVec2(0, 4));
    refreshRomView("lib");
    {   // dòng đường dẫn / số game
        std::string where = A.search[0] ? "Kết quả tìm" : g_browse.empty() ? "roms" : "roms/" + g_browse;
        size_t n = g_romIdx.size();
        if (!A.search[0]) for (auto& f : g_folderRows) n += (size_t)f.count;   // cả game trong thư mục con
        std::string t = A.search[0] || g_filterMode || !g_browse.empty() ? where + " · " + std::to_string(n) + " game" : std::to_string(A.roms.size()) + " GAME · roms";
        if (g_filterMode) t += " · " + std::string(kCatName[g_filterMode]);
        while (t.size() > 44 && (t[0] & 0x80) == 0) t = t.substr(1);   // đường dẫn dài: cắt đầu
        countChip("ui/gamepad.png", t);
    }
    ImGui::Dummy(ImVec2(0, 2));
    {   // lọc theo loại / sắp xếp
        float half = (ImGui::GetContentRegionAvail().x - 8) / 2;
        ImVec2 base = ImGui::GetCursorScreenPos();
        std::string fl = std::string("Lọc: ") + kCatName[g_filterMode] + " ▾";
        std::string st = std::string("Xếp: ") + kSortName[g_sortMode] + " ▾";
        if ((g_filterMode ? ui::blue(fl.c_str(), ImVec2(half, 34)) : ui::soft(fl.c_str(), ImVec2(half, 34)))) { ImGui::OpenPopup("libFilter"); }
        ImGui::SameLine(0, 8);
        if (ui::soft(st.c_str(), ImVec2(half, 34))) ImGui::OpenPopup("libSort");
        ImGui::SetNextWindowPos(ImVec2(base.x, base.y + 38), ImGuiCond_Always);
        if (ImGui::BeginPopup("libFilter")) {
            for (int c = 0; c < 7; ++c) {
                if (c && g_catCount[c] == 0 && c != g_filterMode) continue;   // chỉ hiện loại đang có trong thư viện
                std::string label = std::string(c == g_filterMode ? "✓ " : "    ") + kCatName[c] + "  (" + std::to_string(g_catCount[c]) + ")";
                if (ImGui::Selectable(label.c_str(), c == g_filterMode, 0, ImVec2(250, 34))) { g_filterMode = c; libPrefsSave(); }
            }
            ImGui::EndPopup();
        }
        ImGui::SetNextWindowPos(ImVec2(base.x + half * 2 + 8, base.y + 38), ImGuiCond_Always, ImVec2(1, 0));   // sát mép phải
        if (ImGui::BeginPopup("libSort")) {
            for (int c = 0; c < 5; ++c) {
                std::string label = std::string(c == g_sortMode ? "✓ " : "    ") + kSortName[c];
                if (ImGui::Selectable(label.c_str(), c == g_sortMode, 0, ImVec2(200, 34))) { g_sortMode = c; libPrefsSave(); }
            }
            ImGui::EndPopup();
        }
    }
    ImGui::Dummy(ImVec2(0, 4));
    RomEntry selected;
    bool info = false;
    if (romGrid("lib", "", &selected, &info)) { g_info = selected; g_infoOpen = true; }
    leaveBody();
#else
    header("FBA Online", false, [] {
        rightButtons(4);
        if (ui::headButton("##rf", ui::icon("ui/refresh.png"), "Quét lại thư mục game")) { rescan(); toast("Đã quét lại: " + std::to_string(A.roms.size()) + " game"); }
        ImGui::SameLine(0, 8);
        if (ui::headButton("##fd", ui::icon("ui/folder_add.png"), "Chọn thư mục ROM…")) pickFolder();
        ImGui::SameLine(0, 8);
        if (ui::headButton("##st", ui::icon("ui/settings.png"), "Cài đặt")) A.screen = App::SETTINGS;
        ImGui::SameLine(0, 8);
        if (ui::headButton("##mo", ui::icon("ui/more.png"), "Giới thiệu")) g_showAbout = true;
    });
    enterBody();
    onlineBar();
    ImGui::Dummy(ImVec2(0, 4));
    ui::input("##search", "Tìm game…", A.search, sizeof A.search, 360);
    ImGui::SameLine(0, 16);
    static char dl[64] = "";
    bool go = ui::input("##dl", "Tên ROM để tải, vd kof98", dl, sizeof dl, 240, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ui::blue("⬇  Tải từ Drive", ImVec2(0, ImGui::GetFrameHeight() + 4)) || go) && trim(dl).size()) { openDriveDownload(dl); dl[0] = 0; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Tải zip từ thư mục ROM trên Drive (giống app điện thoại), tự tải kèm game gốc / BIOS nếu thiếu");
    ImGui::Dummy(ImVec2(0, 2));
    countChip("ui/gamepad.png", std::to_string(A.roms.size()) + " ROM");
    ImGui::SameLine(0, 20);
    countChip("ui/folder_small.png", A.paths.romDir.empty() ? "(chưa chọn thư mục)" : A.paths.romDir);
    ImGui::Dummy(ImVec2(0, 2));
    RomEntry r;
    bool info = false;
    // bấm 1 lần = xem thông tin (chờ xem có bấm đúp không), bấm đúp / nút Chơi = vào game
    static double infoAt = 0;
    static RomEntry infoRom;
    if (romGrid("lib", "Chơi", &r, &info)) { infoAt = 0; playOffline(r); }
    else if (info) { infoRom = r; infoAt = now() + ImGui::GetIO().MouseDoubleClickTime; }
    if (infoAt > 0 && now() >= infoAt) { infoAt = 0; g_info = infoRom; g_infoOpen = true; }
    leaveBody();
#endif
}

// ---- online
static void uiLogin() {
    float w = std::min(460.f, ImGui::GetContentRegionAvail().x);
    ImGui::Dummy(ImVec2(0, 10));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - w) * .5f);
    ui::beginCard("login", ImVec2(w, 0), ui::BG, ui::LINE, 24);
    float cw = ImGui::GetContentRegionAvail().x;
    if (auto lg = ui::icon("ui/logo.png")) { ImGui::SetCursorPosX((cw - 72) * .5f + 24); ImGui::Image(lg, ImVec2(72, 72)); }
    ImGui::PushFont(ui::fontBig());
    const char* t = A.registerMode ? "Tạo tài khoản" : "Đăng nhập";
    ImGui::SetCursorPosX((cw - ImGui::CalcTextSize(t).x) * .5f + 24);
    ui::textCol(ui::HEAD, "%s", t);
    ImGui::PopFont();
    ui::subText("Dùng chung tài khoản với app FBA Online trên điện thoại. Chơi online cần có tài khoản.");
    ImGui::Dummy(ImVec2(0, 4));
    ui::textCol(ui::SUB, "Tài khoản");
    ui::input("##u", "tên đăng nhập", A.user, sizeof A.user, cw);
    ui::textCol(ui::SUB, "Mật khẩu");
    bool enter = ui::input("##p", "mật khẩu", A.pass, sizeof A.pass, cw, ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
    if (A.registerMode) { ui::textCol(ui::SUB, "Tên hiển thị"); ui::input("##d", "tên mọi người nhìn thấy", A.display, sizeof A.display, cw); }
    ImGui::Dummy(ImVec2(0, 6));
    bool busy = A.lobby.state() == Lobby::CONNECTING;
    if (busy) ImGui::BeginDisabled();
    if ((ui::orange(busy ? "Đang kết nối…" : (A.registerMode ? "Tạo tài khoản" : "Đăng nhập"), ImVec2(cw, 46)) || (enter && !busy)) && A.user[0]) {
        A.cfg.set("user", A.user); A.cfg.save();
        A.lobby.login(A.server, A.registerMode ? Proto::AUTH_REGISTER : Proto::AUTH_LOGIN, A.user, A.pass, A.display);
    }
    if (busy) ImGui::EndDisabled();
    if (A.lobby.state() == Lobby::FAILED) { ImGui::PushTextWrapPos(); ui::textCol(ui::WARN, "%s", A.lobby.error().c_str()); ImGui::PopTextWrapPos(); }
    ImGui::Dummy(ImVec2(0, 2));
    if (ui::pill(A.registerMode ? "Đã có tài khoản? Đăng nhập" : "Chưa có tài khoản? Tạo mới", ui::BG, ui::HEAD, ImVec2(cw, 36))) A.registerMode = !A.registerMode;
    ui::endCard();
}

static void roomCard(const RoomItem& r, int i, float w) {
    ImGui::PushID(i);
    ui::beginCard("room", ImVec2(w, 0), ui::BG, ui::LINE, 14);
    float cw = ImGui::GetContentRegionAvail().x;
    ImVec2 g0 = ImGui::GetCursorPos();
    ui::avatarDraw(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), 48, r.hostAvatar, r.host);
    ImGui::SetCursorPos(ImVec2(g0.x + 60, g0.y));
    ImGui::BeginGroup();
    ui::textCol(ui::TEXT, "%s", r.title.empty() ? r.game.c_str() : r.title.c_str());
    ImGui::PushFont(ui::fontSmall());
    ui::textCol(ui::SUB, "%s.zip  ·  phòng %s  ·  chủ phòng %s", r.game.c_str(), r.code.c_str(), r.host.c_str());
    ImGui::PopFont();
    ui::badge((std::to_string(r.players) + "/4 người chơi").c_str(), ui::BLUE_BG, ui::BLUE_FG);
    ImGui::SameLine(0, 6);
    if (r.started) ui::badge("đang chơi", ui::SURFACE, ui::SUB); else ui::badge("đang chờ", ui::SURFACE2, ui::OK);
    if (r.spectators > 0) { ImGui::SameLine(0, 6); ui::badge((std::to_string(r.spectators) + " người xem").c_str(), ui::SURFACE, ui::SUB); }
    if (r.locked) { ImGui::SameLine(0, 6); ui::badge("có mật khẩu", 0xFFE9B8, 0xB07A1E); }
    if (!r.names.empty()) { ImGui::PushFont(ui::fontSmall()); ui::textCol(ui::HEAD, "%s", r.names.c_str()); ImGui::PopFont(); }
    ImGui::EndGroup();
    bool have = romOwned(r.game);
    float gh = std::max(48.f, ImGui::GetItemRectSize().y);
    float by = g0.y + std::max(0.f, (gh - 40) * .5f);
    ImGui::SetCursorPos(ImVec2(g0.x + cw - 206, by));
    if (ui::orange(have ? "Vào" : "Tải & vào", ImVec2(118, 40))) startJoin(r.code, false);
    if (!have && ImGui::IsItemHovered()) ImGui::SetTooltip("Chưa có %s.zip — bấm để tự tải từ Drive rồi vào phòng", r.game.c_str());
    ImGui::SetCursorPos(ImVec2(g0.x + cw - 80, by));
    if (ui::blue("Xem", ImVec2(80, 40))) startJoin(r.code, true);
    ImGui::SetCursorPos(ImVec2(g0.x, std::max(g0.y + gh, by + 40)));
    ImGui::Dummy(ImVec2(0, 0));
    ui::endCard();
    ImGui::PopID();
    ImGui::Dummy(ImVec2(0, 4));
}

static void comingSoon(const char* icon, const char* title, const char* text) {
    ImGui::Dummy(ImVec2(0, 10));
    float w = std::min(560.f, ImGui::GetContentRegionAvail().x);
    ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - w) * .5f + ImGui::GetCursorPosX());
    ui::beginCard("soon", ImVec2(w, 0), ui::SURFACE, ui::LINE, 22);
    ui::cardTitle(ui::icon(icon), title);
    ui::subText("%s", text);
    ui::endCard();
}

static void uiOnline() {
    bool on = A.lobby.state() == Lobby::ONLINE;
    Me me = on ? A.lobby.me() : Me{};
    if (header("Chơi online", true, [on, me] {
            if (!on) return;
            std::string n = me.name;
            float tw = ImGui::CalcTextSize(n.c_str()).x;
            rightButtons(1);
            ImVec2 c = ImGui::GetCursorScreenPos();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 a(c.x - tw - 70, c.y - 1), b(c.x - 10, c.y + 43);
            ImGui::SetCursorScreenPos(a);
            if (ImGui::InvisibleButton("##prof", ImVec2(b.x - a.x, b.y - a.y))) g_profileOpen = true;
            bool hov = ImGui::IsItemHovered();
            if (hov) ImGui::SetTooltip("Tài khoản: ảnh đại diện, tên, mật khẩu%s", me.admin ? ", quản trị" : "");
            dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, hov ? 90 : 55), 22);
            ui::avatarDraw(dl, ImVec2(a.x + 4, a.y + 4), 36, me.avatar, me.name);
            dl->AddText(ImVec2(a.x + 48, a.y + 22 - ImGui::GetTextLineHeight() * .5f), IM_COL32_WHITE, n.c_str());
            ImGui::SetCursorScreenPos(c);
            if (ui::headButton("##lo", ui::icon("ui/settings.png"), "Tài khoản")) g_profileOpen = true;
        })) { A.screen = App::LIBRARY; g_creating = false; }
    enterBody();
    if (!on) { uiLogin(); leaveBody(); return; }
    if (me.session != A.cfg.get("session")) { A.cfg.set("session", me.session); A.cfg.save(); }

    // thanh tab có icon (OnlineActivity bên Android)
    struct Tab { const char* icon; const char* name; };
    static const Tab tabs[] = {{"ui/tab_rooms.png", "Phòng"}, {"ui/tab_online.png", "Đang online"}, {"ui/tab_friends.png", "Bạn bè"},
                               {"ui/tab_chat.png", "Chat"}, {"ui/tab_replay.png", "Xem lại"}};
    int nOn = 0;
    for (auto& u : A.lobby.users()) if (u.status != 3) ++nOn;
    int nReq = (int)A.lobby.requests().size();
    int unreadFriends = 0;
    for (auto& f : A.lobby.friends()) unreadFriends += A.lobby.unread(f.uid);
    int counts[5] = {(int)A.lobby.rooms().size(), nOn, (int)A.lobby.friends().size(), -1, -1};
    int badges[5] = {0, A.lobby.unreadTotal(), nReq + unreadFriends, 0, 0};
    for (int i = 0; i < 5; ++i) {
        if (i) ImGui::SameLine(0, 10);
        bool sel = g_onlineTab == i;
        std::string label = std::string(tabs[i].name) + (counts[i] > 0 ? " (" + std::to_string(counts[i]) + ")" : "");
        ImGui::PushID(i);
        if (ui::pill(label.c_str(), sel ? ui::ACCENT : ui::BG, sel ? ui::ON_ACCENT : ui::TEXT, ImVec2(176, 44), sel ? 0 : ui::LINE, ui::icon(tabs[i].icon))) {
            g_onlineTab = i; g_creating = false;
        }
        ImGui::PopID();
        redBadge(ImGui::GetWindowDrawList(), ImVec2(ImGui::GetItemRectMax().x - 6, ImGui::GetItemRectMin().y + 4), badges[i]);
    }
    ImGui::Dummy(ImVec2(0, 4));

    if (g_onlineTab == 0) {
        if (g_creating) {
            if (ui::soft("‹  Quay lại", ImVec2(130, 40))) g_creating = false;
#ifndef FBA_IOS
            ImGui::SameLine(0, 14);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 8);
#endif
            ui::textCol(ui::HEAD, "Chọn game để tạo phòng");
#ifdef FBA_IOS
            ui::input("##search", "Tìm game…", A.search, sizeof A.search, ImGui::GetContentRegionAvail().x);
#else
            ui::input("##search", "Tìm game…", A.search, sizeof A.search, 360);
#endif
            RomEntry r;
            bool info = false;
            if (romGrid("create", "Tạo phòng", &r, &info) || info) { g_creating = false; openCreateDialog(r); }
        } else {
            if (ui::orange("+  Tạo phòng", ImVec2(170, 42))) g_creating = true;
            ImGui::SameLine(0, 14);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 10);
            ui::subText("Bấm Vào để chơi, Xem để xem trận. Thiếu ROM: tự tải từ Drive.");
            float chatW = std::min(380.f, ImGui::GetContentRegionAvail().x * 0.36f);
            float h = ImGui::GetContentRegionAvail().y - 6;
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
            ImGui::BeginChild("rooms", ImVec2(ImGui::GetContentRegionAvail().x - chatW - 16, h), ImGuiChildFlags_AlwaysUseWindowPadding);
            ImGui::PopStyleVar();
            auto rooms = A.lobby.rooms();
            if (rooms.empty()) comingSoon("ui/tab_rooms.png", "Chưa có phòng nào đang mở", "Bấm \"+ Tạo phòng\" để mở phòng mới — người chơi điện thoại và PC đều vào được.");
            float rw = ImGui::GetContentRegionAvail().x;
            for (size_t i = 0; i < rooms.size(); ++i) roomCard(rooms[i], (int)i, rw);
            ImGui::EndChild();
            ImGui::SameLine(0, 16);
            ImGui::BeginGroup();
            chatPanel(h);
            ImGui::EndGroup();
        }
    } else if (g_onlineTab == 3) {
        chatPanel(ImGui::GetContentRegionAvail().y - 6);
    } else if (g_onlineTab == 1) {
        uiUsersTab();
    } else if (g_onlineTab == 2) {
        uiFriendsTab();
    } else {
        uiReplaysTab();
    }

    // mật khẩu phòng
    if (A.pending == App::JOIN_INFO) {
        RoomInfo in = A.lobby.roomInfo(A.pendingCode);
        if (in.done && in.found && in.locked && !A.joinPass[0] && !ImGui::IsPopupOpen("Mật khẩu phòng")) ImGui::OpenPopup("Mật khẩu phòng");
    }
    fitWindowSize(ImVec2(380, 0));
    if (ImGui::BeginPopupModal("Mật khẩu phòng", nullptr, ImGuiWindowFlags_NoResize)) {
        ui::subText("Phòng này có mật khẩu. Hỏi chủ phòng để vào.");
        static char buf[64] = "";
        float cw = ImGui::GetContentRegionAvail().x;
        bool ent = ui::input("##pw", "mật khẩu phòng", buf, sizeof buf, cw, ImGuiInputTextFlags_Password | ImGuiInputTextFlags_EnterReturnsTrue);
        if ((ui::orange("Vào", ImVec2((cw - 10) / 2, 40)) || ent) && buf[0]) {
            strncpy(A.joinPass, buf, sizeof A.joinPass - 1);
            buf[0] = 0;
            ImGui::CloseCurrentPopup();
            continueJoin(A.lobby.roomInfo(A.pendingCode));
        }
        ImGui::SameLine();
        if (ui::soft("Huỷ", ImVec2((cw - 10) / 2, 40))) { A.pending = App::NONE; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    leaveBody();
}

// ---- cài đặt
static void keyButton(int id, int sc, float w = 160) {
    if (id >= 900 && id < 1000) {   // phím cố định (không đổi được)
        ImGui::PushID(id);
        ui::pill(SDL_GetScancodeName((SDL_Scancode)sc), ui::SURFACE2, ui::SUB, ImVec2(w, 34));
        ImGui::PopID();
        return;
    }
    bool wait = A.waitKey == id;
    bool btn = id < 100 || id >= 1000;   // ô nút điều khiển: nhận cả nút tay cầm
    std::string k = wait ? std::string(btn ? "… bấm phím / nút tay cầm …" : "… bấm phím …") : (sc > 0 ? keyName(sc) : std::string("(chưa gán)"));
    ImGui::PushID(id);
    if (wait ? ui::orange(k.c_str(), ImVec2(w, 34)) : ui::soft(k.c_str(), ImVec2(w, 34))) A.waitKey = id;
    ImGui::PopID();
}

static void keyRow(const char* name, int id, int sc) {
    ImVec2 c0 = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(c0.x, c0.y + 8));
    ImGui::TextUnformatted(name);
    ImGui::SetCursorPos(ImVec2(c0.x + 100, c0.y));
    keyButton(id, sc, ImGui::GetContentRegionAvail().x);
}

static int g_keyPlayer = 0;   // đang xem phím của người chơi nào (giống tab P1..P4 Android)
static void keysCards(float colW) {
    ui::beginCard("k1", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("ui/s_control.png"), "Ánh xạ phím (4 người chơi)",
                  "Bấm ô rồi bấm phím hoặc nút tay cầm muốn gán (Backspace = bỏ gán). Tay cầm chưa gán tự nhận: A B X Y RB LB = nút A–F, Back = bỏ xu, Start = bắt đầu.");
    float tw = (ImGui::GetContentRegionAvail().x - 3 * 8) / 4;
    for (int p = 0; p < 4; ++p) {
        if (p) ImGui::SameLine(0, 8);
        std::string t = "P" + std::to_string(p + 1);
        ImGui::PushID(p);
        if (ui::chip(t.c_str(), g_keyPlayer == p, ImVec2(tw, 32))) { g_keyPlayer = p; A.waitKey = -1; }
        ImGui::PopID();
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
    if (g_keyPlayer == 0) ui::subText("Người chơi 1: bàn phím. Tay cầm thứ 1 = P1, thứ 2 = P2, thứ 3 = P3, thứ 4 = P4 (nút tay cầm gán ở đây dùng cho mọi tay cầm).");
    else ui::subText("Phím / nút tay cầm gán ở đây luôn điều khiển người chơi %d. Chơi online: mọi phím đều điều khiển người chơi của máy bạn.", g_keyPlayer + 1);
    ImGui::PopTextWrapPos();
    for (int i = 0; i < B_COUNT; ++i) keyRow(BTN_NAMES[i], g_keyPlayer == 0 ? i : 1000 + g_keyPlayer * 100 + i, A.keys[g_keyPlayer][i]);
    ui::endCard();
}

static void comboKeysCard(float colW) {
    ui::beginCard("k2", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("menu_icons/combo.png"), "Phím gộp", "Mỗi phím bấm ra nhiều nút cùng lúc. Chọn nút trong menu game (Esc → Phím gộp), riêng từng game hoặc tất cả game.");
    for (int i = 0; i < COMBO_SLOTS; ++i) { std::string n = "Gộp " + std::to_string(i + 1); keyRow(n.c_str(), 100 + i, A.comboKeys[i]); }
    ui::endCard();
}

static void macroKeysCard(float colW) {
    ui::beginCard("k3", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("menu_icons/macro.png"), "Phím macro", "Bấm phím = chạy macro số tương ứng của game đang chơi. Tạo macro trong menu game (Esc → Macro).");
    for (int i = 0; i < MACRO_MAX; ++i) { std::string n = "Macro " + std::to_string(i + 1); keyRow(n.c_str(), 200 + i, A.macroKeys[i]); }
    ui::endCard();
}

static void extraKeysCard(float colW) {
    ui::beginCard("k4", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("menu_icons/turbo.png"), "Phím khác", "Voice: nhấn giữ để nói khi chơi online. Auto click: bật / tắt (kiểu Công tắc).");
    keyRow("Nói (voice)", 300, A.voiceKey);
    keyRow("Auto click", 301, A.turboKey);
    keyRow("Bảng phòng", 900, SDL_SCANCODE_TAB);
    keyRow("Chat phòng", 901, SDL_SCANCODE_RETURN);
    ui::endCard();
}

static void resetKeys() {
    for (int p = 0; p < 4; ++p)
        for (int i = 0; i < B_COUNT; ++i) A.keys[p][i] = p == 0 ? DEFAULT_KEYS[i] : 0;
    for (int i = 0; i < COMBO_SLOTS; ++i) A.comboKeys[i] = DEFAULT_COMBO_KEYS[i];
    for (int i = 0; i < MACRO_MAX; ++i) A.macroKeys[i] = DEFAULT_MACRO_KEYS[i];
    A.voiceKey = SDL_SCANCODE_GRAVE; A.turboKey = SDL_SCANCODE_F3;
    saveKeys();
    toast("Đã đưa phím về mặc định");
}

static void uiSettings() {
    if (header("Cài đặt", true, nullptr)) A.screen = App::LIBRARY;
    enterBody();
    ImGui::BeginChild("setscroll", ImVec2(0, 0));
    float gap = 16;
#ifdef FBA_IOS
    const bool oneCol = portrait();   // iPhone dọc: 1 cột
    float colW = oneCol ? ImGui::GetContentRegionAvail().x - 8 : (ImGui::GetContentRegionAvail().x - gap - 8) / 2;   // không có cột phím bàn phím
#else
    float colW = (ImGui::GetContentRegionAvail().x - gap * 2 - 8) / 3;
#endif
    // cột 1: phím
    ImGui::BeginGroup();
#ifdef FBA_IOS
    ui::beginCard("pad", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("ui/s_display.png"), "Phím ảo cảm ứng");
    ui::textCol(ui::SUB, "Skin phím (chạm để dùng)");
    {   // ô skin trên máy có ảnh xem trước (giống bảng chọn skin Android)
        auto list = padSkinList();
        const int cols = 3;
        const float gap = 8;
        float cw = (ImGui::GetContentRegionAvail().x - gap * (cols - 1)) / cols, ph = cw * 0.5f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (size_t i = 0; i < list.size(); ++i) {
            std::string label = list[i] == "default" ? "Mặc định" : list[i] == "skin_fbaonline" ? "FBA Online" : list[i];
            ImGui::PushID((int)i);
            if (i % cols) ImGui::SameLine(0, gap);
            ImVec2 p = ImGui::GetCursorScreenPos(), e(p.x + cw, p.y + ph + 30);
            bool click = ImGui::InvisibleButton("##sk", ImVec2(cw, ph + 30));
            bool on = g_padSkin == list[i];
            dl->AddRectFilled(p, e, ui::col(on ? 0xFFF4EA : ui::BG), 10);
            dl->AddRect(p, e, ui::col(on ? ui::ORANGE1 : ui::LINE), 10, 0, on ? 2.f : 1.f);
            int tw = 0, th = 0;
            ImTextureID tex = skinPreviewTex(localSkinPreview(list[i]), &tw, &th);
            ImVec2 pa(p.x + 5, p.y + 5), pb(e.x - 5, p.y + 5 + ph - 4);
            if (tex) drawPreview(dl, tex, tw, th, pa, pb);
            else {   // thiếu preview.png: tự ghép từ ảnh của skin (cần gạt trái, A B C D phải — như SkinStore.makePreview Android)
                dl->AddRectFilled(pa, pb, IM_COL32(30, 38, 52, 255), 8);
                std::string d = joinPath(joinPath(A.base, "skins"), list[i]);
                auto put = [&](const char* n, float cx, float cy, float r) {
                    int w2 = 0, h2 = 0;
                    if (ImTextureID t2 = skinPreviewTex(joinPath(d, std::string(n) + ".png"), &w2, &h2))
                        drawPreview(dl, t2, w2, h2, ImVec2(cx - r, cy - r), ImVec2(cx + r, cy + r), false);
                };
                float H2 = pb.y - pa.y, W2 = pb.x - pa.x, r = H2 * 0.16f;
                put("ANALOG", pa.x + W2 * 0.24f, pa.y + H2 * 0.5f, H2 * 0.36f);
                put("BUTTON_A", pa.x + W2 * 0.68f, pa.y + H2 * 0.7f, r);
                put("BUTTON_B", pa.x + W2 * 0.86f, pa.y + H2 * 0.7f, r);
                put("BUTTON_C", pa.x + W2 * 0.68f, pa.y + H2 * 0.3f, r);
                put("BUTTON_D", pa.x + W2 * 0.86f, pa.y + H2 * 0.3f, r);
            }
            ImGui::PushFont(ui::fontSmall());
            std::string lb = label.size() > 22 ? label.substr(0, 21) + "…" : label;
            ImVec2 ts = ImGui::CalcTextSize(lb.c_str());
            dl->AddText(ImVec2(p.x + (cw - ts.x) * .5f, p.y + ph + 6), ui::col(on ? ui::TEXT : ui::SUB), lb.c_str());
            ImGui::PopFont();
            if (click && !on) { g_padSkin = list[i]; padSaveCfg(); padReloadSkin(); }
            ImGui::PopID();
        }
    }
    ImGui::Dummy(ImVec2(0, 4));
    int al = (int)std::lround(g_padAlpha * 100), sz = (int)std::lround(g_padSize * 100);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderInt("##alpha", &al, 20, 100, "Độ rõ: %d%%")) { g_padAlpha = al / 100.f; padSaveCfg(); }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderInt("##size", &sz, 60, 160, "Kích thước: %d%%")) { g_padSize = sz / 100.f; padSaveCfg(); }
    if (ImGui::Checkbox("Ẩn phím ảo khi có tay cầm", &g_padHideWithController)) padSaveCfg();
    if (ui::blue("Tải skin từ máy chủ", ImVec2(-1, 36))) { g_skins.refresh(CONFIG_URL); ImGui::OpenPopup("Skin máy chủ"); }
    ImGui::PushTextWrapPos();
    ui::textCol(ui::SUB, "Hoặc chép thư mục skin (như bản Android) vào iFba Online > skins trong ứng dụng Tệp.");
    ImGui::PopTextWrapPos();
    {   // xong một lần tải
        std::string nm, er;
        if (g_skins.takeDone(nm, er)) {
            if (er.empty()) { g_padSkin = nm; padSaveCfg(); padReloadSkin(); toast("Đã tải skin " + nm); }
            else A.modalMsg = "Không tải được skin " + nm + ".\n" + er;
        }
    }
    fitWindowSize(ImVec2(640, 470));
    if (ImGui::BeginPopupModal("Skin máy chủ", nullptr, ImGuiWindowFlags_NoResize)) {
        std::string skinsDir = joinPath(A.base, "skins");
        auto list = g_skins.list();
        if (g_skins.loading()) ui::subText(list.empty() ? "Đang tải danh sách…" : "Đang làm mới danh sách… (đang hiện danh sách đã lưu)");
        else if (!g_skins.listError().empty()) {
            ImGui::PushTextWrapPos();
            ui::textCol(ui::WARN, list.empty() ? "Lỗi: %s" : "Không làm mới được (%s) — đang hiện danh sách đã lưu", g_skins.listError().c_str());
            ImGui::PopTextWrapPos();
        }
        ImGui::BeginChild("sk", ImVec2(0, 340));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float pw = 150, ph = 75;
        for (size_t i = 0; i < list.size(); ++i) {
            auto& s = list[i];
            ImGui::PushID((int)i);
            ImVec2 p = ImGui::GetCursorScreenPos();
            int tw = 0, th = 0;
            ImTextureID tex = skinPreviewTex(g_skins.previewPath(s.name), &tw, &th);
            drawPreview(dl, tex, tw, th, p, ImVec2(p.x + pw, p.y + ph));
            ImGui::Dummy(ImVec2(pw, ph));
            ImGui::SameLine(0, 12);
            ImGui::BeginGroup();
            ImGui::Dummy(ImVec2(0, 6));
            ui::textCol(ui::HEAD, "%s", s.name.c_str());
            ui::subText("%.1f MB%s", s.size / 1048576.0, s.zip.empty() ? "" : " · bản nén");
            ImGui::EndGroup();
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 120);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ph - 34) * .5f);
            long long have = SkinStore::localStamp(skinsDir, s.name);
            bool exists = isDir(joinPath(skinsDir, s.name));
            std::string lbl = g_skins.busy() && g_skins.busyName() == s.name ? std::to_string(g_skins.percent()) + "%" : !exists ? "Tải xuống" : have < s.t ? "Cập nhật" : "Đã có";
            bool dis = g_skins.busy() || (exists && have >= s.t);
            if (dis) ImGui::BeginDisabled();
            if (ui::orange(lbl.c_str(), ImVec2(120, 34))) g_skins.download(CONFIG_URL, skinsDir, s);
            if (dis) ImGui::EndDisabled();
            ImGui::Dummy(ImVec2(0, 2));
            ImGui::Separator();
            ImGui::PopID();
        }
        ImGui::EndChild();
        if (g_skins.busy()) ImGui::ProgressBar(g_skins.percent() / 100.f, ImVec2(-1, 22));
        if (ui::soft("Đóng", ImVec2(-1, 38))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ui::endCard();
    ImGui::Dummy(ImVec2(0, 6));
    keysCards(colW);   // bàn phím / tay cầm Bluetooth: 4 người chơi (giống Android)
#else
    keysCards(colW);
#endif
    ImGui::EndGroup();
#ifdef FBA_IOS
    if (oneCol) ImGui::Dummy(ImVec2(0, gap * .5f)); else
#endif
    ImGui::SameLine(0, gap);
#ifndef FBA_IOS
    // cột 2: phím gộp + macro
    ImGui::BeginGroup();
    comboKeysCard(colW);
    ImGui::Dummy(ImVec2(0, 6));
    macroKeysCard(colW);
    ImGui::Dummy(ImVec2(0, 6));
    extraKeysCard(colW);
    ImGui::Dummy(ImVec2(0, 6));
    if (ui::soft("Đưa tất cả phím về mặc định", ImVec2(colW, 40))) resetKeys();
    ImGui::EndGroup();
    ImGui::SameLine(0, gap);
#endif
    // cột 3: thư mục, hiển thị, âm thanh, máy chủ
    ImGui::BeginGroup();
    ui::beginCard("c1", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("ui/s_folder.png"), "Thư mục game");
    ImGui::PushTextWrapPos(); ui::textCol(ui::TEXT, "%s", A.paths.romDir.c_str()); ImGui::PopTextWrapPos();
    float bw = (ImGui::GetContentRegionAvail().x - 10) / 2;
#ifdef _WIN32
    if (ui::blue("Đổi thư mục…", ImVec2(bw, 36))) pickFolder();
    ImGui::SameLine();
#endif
    if (ui::soft("Quét lại", ImVec2(bw, 36))) { rescan(); toast("Đã quét lại: " + std::to_string(A.roms.size()) + " game"); }
    ui::endCard();
    ImGui::Dummy(ImVec2(0, 6));
    ui::beginCard("c2", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("ui/s_display.png"), "Hiển thị");
    bool fs = g_fullscreen;
#ifndef FBA_IOS
    if (ImGui::Checkbox("Toàn màn hình (F11)", &fs)) setFullscreen(fs);
#else
    (void)fs;
#endif
    ImGui::TextUnformatted("Làm mịn hình game");
    if (ImGui::RadioButton("Mượt", A.smooth != 3)) setSmooth(1);
    ImGui::SameLine();
    if (ImGui::RadioButton("AI nhẹ", A.smooth == 3)) setSmooth(3);
    if (A.smooth == 3) { ImGui::PushTextWrapPos(); ui::textCol(ui::WARN, "AI nhẹ: cạnh chéo mịn, nét hơn nhưng tốn CPU hơn một chút (máy yếu có thể giật)."); ImGui::PopTextWrapPos(); }
    ImGui::TextUnformatted("Tỉ lệ màn hình");
    for (int i = 0; i < 4; ++i) { if (i) ImGui::SameLine(); if (ImGui::RadioButton(kAspectNames[i], A.aspectMode == i)) setAspect(i); }
    ui::endCard();
    ImGui::Dummy(ImVec2(0, 6));
    ui::beginCard("c3", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("ui/s_sound.png"), "Âm thanh");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderInt("##vol", &A.volume, 0, 100, "Âm lượng %d%%")) { A.cfg.set("volume", std::to_string(A.volume)); A.cfg.save(); }
    ui::endCard();
    ImGui::Dummy(ImVec2(0, 6));
    ui::beginCard("c5", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("ui/tab_chat.png"), "Voice chat", "Nói chuyện trong phòng online (giống app điện thoại). Nhấn giữ phím nói hoặc nút micro.");
    if (ImGui::Checkbox("Bật voice khi chơi online", &A.voiceOn)) { A.cfg.set("voice_on", A.voiceOn ? "1" : "0"); A.cfg.save(); }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderInt("##vv", &A.voiceVolume, 0, 200, "Âm lượng voice %d%%")) {
        A.cfg.set("voice_volume", std::to_string(A.voiceVolume)); A.cfg.save();
        A.voice.volume = A.voiceVolume / 100.f;
    }
    ui::endCard();
    ImGui::Dummy(ImVec2(0, 6));
    ui::beginCard("c6", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("menu_icons/turbo.png"), "Auto click");
    uiTurboPanel();
    ui::endCard();
    ImGui::Dummy(ImVec2(0, 6));
    ui::beginCard("c4", ImVec2(colW, 0));
    ui::cardTitle(ui::icon("ui/s_other.png"), "Máy chủ online", "Để mặc định nếu chơi chung với app điện thoại.");
    if (ui::input("##srv", "ip:cổng", A.server, sizeof A.server, -1)) { A.cfg.set("server", A.server); A.cfg.set("server_custom", "1"); A.cfg.save(); }
    ui::endCard();
    ImGui::EndGroup();
    ImGui::Dummy(ImVec2(0, 10));
    ImGui::EndChild();
    leaveBody();
}

// ---- menu trong game
/** Tiền tố tuỳ chọn lõi hiện ở ô DIP / "Tuỳ chọn": FBNeo = DIP, OpenBOR = anybor_*, PS1 = pcsx_rearmed_*. */
static const char* coreOptPrefix() {
#ifdef FBA_IOS
    if (A.game.consoleSys() == SYS_PS1) return "pcsx_rearmed_";
#endif
    return A.game.pak() ? "anybor_" : "fbneo-dipswitch-";
}
/** Khoá fbapc.ini nhớ tuỳ chọn lõi riêng từng game (OpenBOR / PS1), "" = không nhớ (DIP FBNeo đi theo lõi như cũ). */
static std::string coreOptKey(const std::string& set) {
#ifdef FBA_IOS
    if (A.game.consoleSys() == SYS_PS1) return "psopt_" + set;
#endif
    return A.game.pak() ? "obopt_" + set : "";
}

static void optionList(const char* prefix, bool cheat) {
    bool online = A.game.netActive();
    bool host = !online || A.game.netSlot() == 0;
    auto opts = parseOptions(Engine::get().optionsToString());
    int shown = 0;
    float w = ImGui::GetContentRegionAvail().x;
    for (auto& o : opts) {
        if (!startsWith(o.key, prefix) || !o.visible) continue;
        ++shown;
        std::string name = o.desc;
        // bỏ "[x.ini]" / "Cheat:" ở đầu
        while (true) {
            std::string n = trim(name);
            if (!n.empty() && n[0] == '[') { size_t e = n.find(']'); if (e != std::string::npos) { n = trim(n.substr(e + 1)); } }
            if (startsWith(lower(n), "cheat:")) n = trim(n.substr(6));
            if (n == name) break;
            name = n;
        }
        ImGui::PushID(o.key.c_str());
        ui::beginCard("opt", ImVec2(w - 6, 0), ui::BG, ui::LINE, 10);
        ImVec2 c0 = ImGui::GetCursorPos();
        float half = ImGui::GetContentRegionAvail().x * 0.55f;
        ImGui::PushTextWrapPos(c0.x + half - 10);
        ImGui::SetCursorPos(ImVec2(c0.x, c0.y + 6));
        ImGui::TextWrapped("%s", name.c_str());
        ImGui::PopTextWrapPos();
        float yEnd = ImGui::GetCursorPosY();
        ImGui::SetCursorPos(ImVec2(c0.x + half, c0.y));
        if (!host) ImGui::BeginDisabled();
        // cheat chỉ có bật / tắt: 2 chip giống Android; còn lại: danh sách chọn
        bool onoff = cheat && o.values.size() == 2;
        if (onoff) {
            bool isOn = o.current != o.values[0].first;
            float cw2 = (ImGui::GetContentRegionAvail().x - 8) / 2;
            if (ui::chip("TẮT", !isOn, ImVec2(cw2, 32)) && isOn) A.game.setGameOption(o.key, o.values[0].first);
            ImGui::SetCursorPos(ImVec2(c0.x + half + cw2 + 8, c0.y));
            if (ui::chip("BẬT", isOn, ImVec2(cw2, 32)) && !isOn) A.game.setGameOption(o.key, o.values[1].first);
        } else {
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##v", o.labelOf(o.current).c_str())) {
                for (auto& v : o.values) if (ImGui::Selectable(v.second.c_str(), v.first == o.current)) {
                    A.game.setGameOption(o.key, v.first);
                    if (!cheat && !coreOptKey(A.game.set()).empty()) {   // OpenBOR / PS1: nhớ riêng từng game (lần mở sau nạp lõi với tuỳ chọn này)
                        std::string k = coreOptKey(A.game.set()), out;
                        for (auto& kv : split(A.cfg.get(k), ';')) {
                            auto eq = kv.find('=');
                            if (eq != std::string::npos && kv.substr(0, eq) != o.key) out += kv + ";";
                        }
                        out += o.key + "=" + v.first;
                        A.cfg.set(k, out);
                        A.cfg.save();
                    }
                    if (!cheat) toast("Đã đổi — bấm \"Chơi lại\" để áp dụng");
                }
                ImGui::EndCombo();
            }
        }
        if (!host) ImGui::EndDisabled();
        if (ImGui::GetCursorPosY() < yEnd) { ImGui::SetCursorPosY(yEnd); ImGui::Dummy(ImVec2(0, 0)); }
        ui::endCard();
        ImGui::PopID();
    }
    const bool coreOpts = !cheat && !coreOptKey(A.game.set()).empty();
    if (!shown) ui::subText(cheat ? "Game này chưa có cheat (để file <tên game>.ini trong thư mục cheats cạnh ROM)." : coreOpts ? "Lõi không có tuỳ chọn." : "Game này không có DIP.");
    if (shown && coreOpts) {   // OpenBOR / PS1: đổi tuỳ chọn => khởi động lại lõi ngay
        ImGui::PushTextWrapPos();
        ui::subText(A.game.pak() ? "Tuỳ chọn được nhớ riêng cho game này. Đổi engine xong bấm nút dưới để chạy lại game bằng engine mới (lưu trong game vẫn giữ)."
                                 : "Tuỳ chọn được nhớ riêng cho game này. Vài mục (BIOS…) cần chơi lại mới có tác dụng.");
        ImGui::PopTextWrapPos();
        if (ui::orange("Chơi lại để áp dụng", ImVec2(-1, 40))) { Engine::get().reset(); A.menuOpen = false; A.showDip = false; }
    }
    if (!host) ui::subText("Chỉ chủ phòng mới đổi được (áp dụng cho cả phòng).");
}

static void doService() {
    if (A.game.netActive()) {
        if (A.game.netSlot() != 0) { toast("Chỉ chủ phòng mới mở được cài đặt máy"); return; }
        A.game.sendNetOptions(false, true);
        toast("Cả phòng vào menu cài đặt máy");
    } else if (!Engine::get().serviceMenu()) toast("Không vào được menu cài đặt");
    A.menuOpen = false;
}

static void doReset() {
    if (A.game.netActive()) {
        if (A.game.netSlot() != 0) { toast("Chỉ chủ phòng mới cho chơi lại được"); return; }
        A.game.sendNetOptions(true);
    } else Engine::get().reset();
    A.menuOpen = false;
}

#include "ui_slots.inc"
static void doSave() { openSlots(true); }    // bảng 8 ô lưu (giống Android)
static void doLoad() { openSlots(false); }

enum Panel { P_NONE, P_DIP, P_CHEAT, P_COMBO, P_MACRO, P_KEYS, P_TURBO, P_HUD };
static void openPanel(Panel p) {
    A.menuOpen = true;
    bool same = (p == P_DIP && A.showDip) || (p == P_CHEAT && A.showCheat) || (p == P_COMBO && A.showCombo) || (p == P_MACRO && A.showMacro) || (p == P_KEYS && g_showKeys) || (p == P_TURBO && g_showTurbo) || (p == P_HUD && g_showHud);
    A.showDip = A.showCheat = A.showCombo = A.showMacro = g_showKeys = g_showTurbo = g_showHud = false;
    if (same) return;
    if (p == P_CHEAT && A.game.netActive() && A.game.netSlot() != 0) { toast("Chỉ chủ phòng mới bật cheat được"); return; }
    if (p == P_DIP) A.showDip = true;
    if (p == P_CHEAT) A.showCheat = true;
    if (p == P_KEYS) g_showKeys = true;
    if (p == P_TURBO) g_showTurbo = true;
    if (p == P_HUD) g_showHud = true;
    if (p == P_COMBO) { A.showCombo = true; A.comboEdit = loadCombos(A.cfg, A.game.set()); A.comboOrig = A.comboEdit; }
    if (p == P_MACRO) { A.showMacro = true; A.macroProj.clear(); A.macroEditIdx = -2; A.newProject = false; }
}

// ---------------------------------------------------------------- phím gộp
static const char* FIRE_LABELS[6] = {"A", "B", "C", "D", "E", "F"};

static void scopeChips(bool& perGame, const char* allLabel) {
    std::string me = "Riêng game này (" + A.game.set() + ")";
    if (ui::chip(me.c_str(), perGame)) perGame = true;
    ImGui::SameLine(0, 8);
    if (ui::chip(allLabel, !perGame)) perGame = false;
}

static void uiCombo() {
    if (A.comboEdit.size() < COMBO_SLOTS) A.comboEdit.resize(COMBO_SLOTS);
    if (A.comboOrig.size() < COMBO_SLOTS) A.comboOrig.resize(COMBO_SLOTS);
    bool comboChanged = false;
    ui::textCol(ui::HEAD, "%s", A.game.set().c_str());
    ui::subText(comboPerGame(A.cfg, A.game.set()) ? "Game này đang dùng bộ phím gộp riêng." : "Game này đang dùng bộ phím gộp chung cho mọi game.");
    {   // chỉnh xong => chọn lưu cho riêng game này hoặc cho tất cả game (đặt ngay trên đầu để luôn thấy)
        float avail = ImGui::GetContentRegionAvail().x;
        int saveAs = -1;   // 1 = riêng game này, 0 = tất cả game
        if (ui::orange("Lưu cho game này", ImVec2(avail, 40))) saveAs = 1;
        if (ui::orange("Lưu cho tất cả game", ImVec2(avail, 40))) saveAs = 0;
        if (saveAs >= 0) {
            saveCombos(A.cfg, A.game.set(), saveAs == 1, A.comboEdit);
            reloadGameKeys();
            A.comboOrig = A.comboEdit;
            A.showCombo = false; A.waitKey = -1;   // lưu xong tự đóng bảng
            toast(saveAs == 1 ? "Đã lưu phím gộp cho riêng game này" : "Đã lưu phím gộp cho tất cả game");
        }
        float hw = (avail - 8) / 2;
        if (ui::soft("Mặc định", ImVec2(avail, 36))) { for (auto& c : A.comboEdit) c = 0; }
        if (A.comboEdit != A.comboOrig) ui::subText("Có thay đổi chưa lưu.");
    }

#ifdef FBA_IOS
    for (auto& c : A.comboEdit) c &= ~(1u << B_START);   // iPhone: không gộp với Start
    for (auto& c : A.comboOrig) c &= ~(1u << B_START);
    // màn hẹp (dọc): các nút A–F xuống hàng dưới để không bị cắt
    const bool narrow = ImGui::GetContentRegionAvail().x < 500;
#endif
    auto names = A.game.fireNames();
    ImGui::Dummy(ImVec2(0, 2));
    for (int i = 0; i < COMBO_SLOTS; ++i) {
        ImGui::PushID(i);
        ui::beginCard("cmb", ImVec2(-6, 0), ui::BG, ui::LINE, 10);
        ImVec2 c0 = ImGui::GetCursorPos();
        ImGui::SetCursorPos(ImVec2(c0.x, c0.y + 6));
        ui::textCol(ui::HEAD, "Gộp %d", i + 1);
        ImGui::SetCursorPos(ImVec2(c0.x + 72, c0.y + 8));
#ifdef FBA_IOS
        ImGui::PushFont(ui::fontSmall()); ui::textCol(ui::SUB, A.comboEdit[i] ? "nút trên màn hình" : "trống"); ImGui::PopFont();
#else
        ImGui::PushFont(ui::fontSmall()); ui::textCol(ui::SUB, "phím %s", A.comboKeys[i] > 0 ? SDL_GetScancodeName((SDL_Scancode)A.comboKeys[i]) : "chưa gán"); ImGui::PopFont();
#endif
        float x = c0.x + 190, chipY = c0.y, chipGap = 6.f, chipW = 44.f, startW = 70.f;
#ifdef FBA_IOS
        if (narrow) { x = c0.x; chipY = c0.y + 38; chipGap = 5.f; chipW = 40.f; }
#endif
#ifdef FBA_IOS
        const int chipN = 5;   // A–F (không có Start)
#else
        const int chipN = 6;
#endif
        for (int f = 0; f <= chipN; ++f) {
            uint32_t bit = f < 6 ? 1u << (B_A + f) : 1u << B_START;
            bool on = A.comboEdit[i] & bit;
            ImGui::PushID(f);
            ImGui::SetCursorPos(ImVec2(x, chipY));
            float bw = f < 6 ? chipW : startW;
            if (ui::chip(f < 6 ? FIRE_LABELS[f] : "Start", on, ImVec2(bw, 32))) { A.comboEdit[i] ^= bit; comboChanged = true; }
            if (f < 6 && f < (int)names.size() && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", names[f].c_str());
            ImGui::PopID();
            x += bw + chipGap;
        }
        ui::endCard();
        ImGui::PopID();
    }
    (void)comboChanged;
#ifndef FBA_IOS
    if (ui::soft("Đổi phím bấm", ImVec2(150, 40))) openPanel(P_KEYS);
#else
    ui::subText("Mỗi ô có nút được chọn => thêm 1 nút gộp trên phím ảo (dời / đổi cỡ trong \"Chỉnh phím ảo\"). Bấm một trong hai nút Lưu, rồi Chơi tiếp để thấy nút.");
#endif
}

// ---------------------------------------------------------------- macro
static void uiMacroEditor() {
    std::vector<Macro> list = loadMacros(A.cfg, A.macroProj);
    ImGui::PushFont(ui::fontBig()); ui::textCol(ui::HEAD, A.macroEditIdx < 0 ? "Tạo macro" : "Sửa macro"); ImGui::PopFont();
    ui::textCol(ui::SUB, "Tên nút (tối đa 5 ký tự)");
    ui::input("##mn", "M1", A.macroName, 6, 160);
    // mẫu nhanh
    ui::textCol(ui::SUB, "Mẫu nhanh (thay toàn bộ các bước)");
    const uint32_t U = 1u << B_UP, D = 1u << B_DOWN, L = 1u << B_LEFT, R = 1u << B_RIGHT, FA = 1u << B_A;
    struct T { const char* n; std::vector<MacroStep> st; };
    std::vector<T> tpl = {
        {"↓↘→+A", {{D, 3}, {D | R, 3}, {R | FA, 4}}},
        {"→↓↘+A", {{R, 3}, {D, 3}, {D | R | FA, 4}}},
        {"↓↙←+A", {{D, 3}, {D | L, 3}, {L | FA, 4}}},
        {"←↙↓↘→+A", {{L, 3}, {D | L, 3}, {D, 3}, {D | R, 3}, {R | FA, 4}}},
    };
    for (size_t i = 0; i < tpl.size(); ++i) { if (i) ImGui::SameLine(0, 8); if (ui::blue(tpl[i].n, ImVec2(0, 34))) A.macroSteps = tpl[i].st; }
    // giữ bao nhiêu khung
    ui::textCol(ui::SUB, "Bước mới · giữ bao nhiêu khung (60 khung = 1 giây)");
    const int durs[] = {1, 2, 3, 4, 5, 6, 8, 10, 15, 20, 30, 60};
    for (int i = 0; i < 12; ++i) {
        if (i) ImGui::SameLine(0, 6);
        ImGui::PushID(500 + i);
        if (ui::chip(std::to_string(durs[i]).c_str(), A.stepFrames == durs[i], ImVec2(40, 32))) A.stepFrames = durs[i];
        ImGui::PopID();
    }
    // hướng
    ui::textCol(ui::SUB, "Bước mới · hướng");
    struct Dd { const char* n; uint32_t m; };
    Dd dirs[] = {{"·", 0}, {"↑", U}, {"↗", U | R}, {"→", R}, {"↘", D | R}, {"↓", D}, {"↙", D | L}, {"←", L}, {"↖", U | L}};
    for (int i = 0; i < 9; ++i) {
        if (i) ImGui::SameLine(0, 6);
        ImGui::PushID(1000 + i);
        if (ui::chip(dirs[i].n, A.stepDir == dirs[i].m, ImVec2(42, 34))) A.stepDir = dirs[i].m;
        ImGui::PopID();
    }
    // nút
    ui::textCol(ui::SUB, "Bước mới · nút (chọn nhiều)");
    int fc = std::max(1, std::min(6, A.game.fireCount()));
    std::vector<std::pair<std::string, uint32_t>> btns;
    for (int f = 0; f < fc; ++f) btns.push_back({FIRE_LABELS[f], 1u << (B_A + f)});
    btns.push_back({"Bỏ xu", 1u << B_COIN});
    btns.push_back({"Bắt đầu", 1u << B_START});
    for (size_t i = 0; i < btns.size(); ++i) {
        if (i) ImGui::SameLine(0, 6);
        ImGui::PushID(2000 + (int)i);
        if (ui::chip(btns[i].first.c_str(), A.stepFire & btns[i].second, ImVec2(i < (size_t)fc ? 42 : 0, 34))) A.stepFire ^= btns[i].second;
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(0, 2));
    if (ui::orange("+ Thêm bước", ImVec2(150, 38))) {
        if (!A.stepDir && !A.stepFire) toast("Chọn hướng hoặc nút (hoặc bấm \"Nghỉ\")");
        else A.macroSteps.push_back({A.stepDir | A.stepFire, A.stepFrames});
    }
    ImGui::SameLine(0, 8);
    if (ui::soft("Nghỉ", ImVec2(90, 38))) A.macroSteps.push_back({0, A.stepFrames});
    ImGui::SameLine(0, 8);
    if (ui::soft("Xoá bước cuối", ImVec2(150, 38)) && !A.macroSteps.empty()) A.macroSteps.pop_back();
    // các bước: dưới cùng
    ui::textCol(ui::SUB, "Các bước (số trong ngoặc = số khung hình giữ)");
    std::string st;
    for (auto& x : A.macroSteps) st += stepText(x) + "  ";
    ui::beginCard("steps", ImVec2(-6, 0), ui::SURFACE, ui::LINE, 10);
    ImGui::TextWrapped("%s", st.empty() ? "(chưa có bước nào)" : st.c_str());
    ui::endCard();
    ImGui::Dummy(ImVec2(0, 2));
    if (ui::orange("Lưu", ImVec2(120, 40))) {
        if (A.macroSteps.empty()) toast("Macro chưa có bước nào");
        else {
            Macro m; m.name = trim(A.macroName); if (m.name.empty()) m.name = "M" + std::to_string(list.size() + 1); m.steps = A.macroSteps;
            if (A.macroEditIdx >= 0 && A.macroEditIdx < (int)list.size()) list[A.macroEditIdx] = m; else list.push_back(m);
            if (A.cfg.get("macroTitle_" + A.macroProj).empty()) A.cfg.set("macroTitle_" + A.macroProj, macroTitle(A.cfg, A.macroProj));
            saveMacros(A.cfg, A.macroProj, list);
            reloadGameKeys();
            toast("Đã lưu macro " + m.name);
            A.macroEditIdx = -2;
        }
    }
    ImGui::SameLine(0, 8);
    if (ui::soft("Huỷ", ImVec2(120, 40))) A.macroEditIdx = -2;
}

static void uiMacro() {
    std::string set = A.game.set();
    if (A.macroEditIdx > -2) { uiMacroEditor(); return; }
    if (A.newProject) {
        ImGui::PushFont(ui::fontBig()); ui::textCol(ui::HEAD, "Thêm dự án macro"); ImGui::PopFont();
        ui::textCol(ui::SUB, "Tên dự án");
        ui::input("##pn", "tên dự án", A.newProjectName, sizeof A.newProjectName, 340);
        ui::textCol(ui::SUB, "Dùng cho:");
        bool perGame = !A.newProjectAll;
        scopeChips(perGame, "Tất cả game");
        if (perGame == A.newProjectAll) {
            A.newProjectAll = !perGame;
            std::string t = A.newProjectAll ? "Tất cả game" : A.db.title(set);
            strncpy(A.newProjectName, t.c_str(), sizeof A.newProjectName - 1);
        }
        ImGui::Dummy(ImVec2(0, 2));
        if (ui::orange("Tạo", ImVec2(120, 40))) {
            std::string p = A.newProjectAll ? "*" : set;
            std::string t = trim(A.newProjectName);
            A.cfg.set("macroTitle_" + p, t.empty() ? (p == "*" ? "Tất cả game" : A.db.title(set)) : t);
            A.cfg.save();
            reloadGameKeys();
            A.macroProj = p; A.newProject = false;
        }
        ImGui::SameLine(0, 8);
        if (ui::soft("Huỷ", ImVec2(120, 40))) A.newProject = false;
        return;
    }
    if (A.macroProj.empty()) {
        std::string active = activeMacroProject(A.cfg, set);
        ui::subText("Mỗi dự án là một bộ macro cho 1 game: chơi game nào thì tự dùng dự án của game đó. "
                    "Dự án \"Tất cả game\" dùng cho game chưa có dự án riêng.");
        ui::textCol(ui::SUB, "Đang dùng cho game này:"); ImGui::SameLine(); ui::textCol(0xE07B2E, "%s", macroTitle(A.cfg, active).c_str());
        auto projects = macroProjects(A.cfg);
        std::sort(projects.begin(), projects.end(), [&](const std::string& a, const std::string& b) {
            auto rank = [&](const std::string& x) { return x == set ? 0 : x == "*" ? 1 : 2; };
            return rank(a) != rank(b) ? rank(a) < rank(b) : lower(macroTitle(A.cfg, a)) < lower(macroTitle(A.cfg, b));
        });
        if (projects.empty()) ui::subText("Chưa có dự án macro nào.");
        float w = ImGui::GetContentRegionAvail().x - 6;
        for (auto& p : projects) {
            ImGui::PushID(p.c_str());
            ImVec2 a = ImGui::GetCursorScreenPos();
            bool click = ImGui::InvisibleButton("##pj", ImVec2(w, 58));
            bool hov = ImGui::IsItemHovered();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 b(a.x + w, a.y + 58);
            ui::shadow(dl, a, b, 14);
            dl->AddRectFilled(a, b, ui::col(p == active ? 0xFFF4EA : (hov ? 0xF7FBFE : ui::BG)), 14);
            dl->AddRect(a, b, ui::col(p == active ? ui::ACCENT : (hov ? ui::SEA : ui::LINE)), 14, 0, 1.3f);
            if (auto ic = ui::icon("menu_icons/macro.png")) dl->AddImage(ic, ImVec2(a.x + 12, a.y + 11), ImVec2(a.x + 48, a.y + 47));
            dl->AddText(ImVec2(a.x + 60, a.y + 8), ui::col(ui::TEXT), (macroTitle(A.cfg, p) + (p == active ? "   ● đang dùng" : "")).c_str());
            ImGui::PushFont(ui::fontSmall());
            std::string sub = (p == "*" ? std::string("Mọi game") : "Game: " + p) + "  ·  " + std::to_string(loadMacros(A.cfg, p).size()) + " macro";
            dl->AddText(ImVec2(a.x + 60, a.y + 33), ui::col(ui::SUB), sub.c_str());
            ImGui::PopFont();
            if (click) A.macroProj = p;
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(0, 2));
        if (ui::orange("+ Thêm dự án macro", ImVec2(230, 40))) {
            A.newProject = true; A.newProjectAll = false;
            strncpy(A.newProjectName, A.db.title(set).c_str(), sizeof A.newProjectName - 1);
        }
        return;
    }
    // trong 1 dự án
    std::vector<Macro> list = loadMacros(A.cfg, A.macroProj);
    if (ui::soft("‹  Dự án", ImVec2(110, 36))) { A.macroProj.clear(); return; }
    ImGui::SameLine(0, 12);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 7);
    ui::textCol(ui::HEAD, "Macro · %s", macroTitle(A.cfg, A.macroProj).c_str());
    ui::subText(A.macroProj == "*" ? "Dùng cho mọi game chưa có dự án riêng." : "Chỉ dùng khi chơi %s.", A.macroProj.c_str());
    if (list.empty()) ui::subText("Chưa có macro nào.");
    for (size_t i = 0; i < list.size(); ++i) {
        ImGui::PushID((int)i);
        std::string st;
        for (auto& x : list[i].steps) st += stepText(x) + " ";
        ui::beginCard("mc", ImVec2(-6, 0), ui::BG, ui::LINE, 12);
        ImGui::BeginGroup();
        ui::textCol(ui::TEXT, "%d. %s", (int)i + 1, list[i].name.c_str());
        ImGui::SameLine(0, 10);
#ifdef FBA_IOS
        ui::badge("nút trên màn hình", ui::BLUE_BG, ui::BLUE_FG);
#else
        ui::badge(("phím " + std::string(A.macroKeys[i] > 0 ? SDL_GetScancodeName((SDL_Scancode)A.macroKeys[i]) : "chưa gán")).c_str(), ui::BLUE_BG, ui::BLUE_FG);
#endif
        ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x - 170);
        ImGui::PushFont(ui::fontSmall()); ui::textCol(ui::SUB, "%s", st.c_str()); ImGui::PopFont();
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 160 + 12);
        if (ui::blue("Sửa", ImVec2(74, 34))) {
            A.macroEditIdx = (int)i; A.macroSteps = list[i].steps;
            strncpy(A.macroName, list[i].name.c_str(), 5); A.macroName[5] = 0;
        }
        ImGui::SameLine(0, 6);
        bool del = ui::danger("Xoá", ImVec2(74, 34));
        ui::endCard();
        if (del) { list.erase(list.begin() + i); saveMacros(A.cfg, A.macroProj, list); reloadGameKeys(); ImGui::PopID(); break; }
        ImGui::PopID();
    }
    ImGui::Dummy(ImVec2(0, 2));
    if (list.size() < (size_t)MACRO_MAX && ui::orange("+ Tạo macro mới", ImVec2(190, 40))) {
        A.macroEditIdx = -1; A.macroSteps.clear(); A.stepDir = A.stepFire = 0; A.stepFrames = 3;
        snprintf(A.macroName, sizeof A.macroName, "M%d", (int)list.size() + 1);
    }
    ImGui::SameLine(0, 8);
    static std::string confirmDel;
    bool sure = confirmDel == A.macroProj;
    if (ui::danger(sure ? "Bấm lần nữa để xoá" : "Xoá dự án này", ImVec2(200, 40))) {
        if (sure) { deleteMacroProject(A.cfg, A.macroProj); reloadGameKeys(); A.macroProj.clear(); confirmDel.clear(); }
        else confirmDel = A.macroProj;
    }
}

// ---- Tăng tốc game (giống Android): nút ảo trên màn hình, x1 → x2 → x4 → x8 (chỉ khi chơi một mình) ----
static const int kSpeeds[] = {1, 2, 4, 8};
static bool soloSpeedAllowed() { return !A.game.netActive() && !A.replayOn; }
static void setGameSpeed(int s) {
    if (!soloSpeedAllowed()) s = 1;
    Engine::get().gameSpeed(s);
}
static void cycleGameSpeed() {
    if (!soloSpeedAllowed()) { toast("Tăng tốc chỉ dùng khi chơi một mình"); return; }
    int cur = Engine::get().gameSpeed(), i = 0;
    while (i < 4 && kSpeeds[i] != cur) ++i;
    setGameSpeed(kSpeeds[(i + 1) % 4]);
    toast("Tốc độ game: x" + std::to_string(Engine::get().gameSpeed()));
}

// ---- HUD trợ lý IGS: máu kẻ địch / số sát thương / vật phẩm (chỉ game IGS PGM) ----
static int g_hudProfile = 0;   // hồ sơ HUD của game đang chơi (0 = game không hỗ trợ)
static void applyIgsHud() {
    std::string parent;
    if (auto g = A.db.get(A.game.set())) parent = g->parent;
    g_hudProfile = IgsHud::profileFor(A.game.set(), parent);
    bool on = g_hudProfile != IgsHud::PROF_NONE && (A.hudHp || A.hudDmg || (IgsHud::supportsItems(g_hudProfile) && A.hudItem));
    Engine::get().setIgsHudProfile(on ? g_hudProfile : 0);
}
static void uiHudPanel() {
    bool changed = false;
    if (ImGui::Checkbox("Thanh máu kẻ địch", &A.hudHp)) changed = true;
    if (ImGui::Checkbox("Số sát thương bay lên", &A.hudDmg)) changed = true;
    if (IgsHud::supportsItems(g_hudProfile)) {
        if (ImGui::Checkbox("Vật phẩm đang chọn (P1–P4)", &A.hudItem)) changed = true;
    }
    ui::subText("Icon vật phẩm lấy từ thư mục igs_items cạnh app (thiếu thì hiện mã).");
    if (changed) {
        A.cfg.set("hud_hp", A.hudHp ? "1" : "0");
        A.cfg.set("hud_dmg", A.hudDmg ? "1" : "0");
        A.cfg.set("hud_item", A.hudItem ? "1" : "0");
        A.cfg.save();
        applyIgsHud();
    }
}

#include "ui_hud.inc"

static void uiGameOverlay(int W, int H, float top) {
    if (A.game.netActive() || A.replayOn) nameBar(W, top);
    uiRoomPanel(W, H, top);
    uiGameChat(W, H);
    uiReplayBar(W, H);
    if (A.screen != App::PLAYING) return;
    hudPoll();
    uiIgsHud();
#ifdef FBA_IOS
    // Nút tăng tốc ảo trên màn hình (giống Android): chạm để đổi x1 → x2 → x4 → x8. Chỉ khi chơi một mình, menu đóng, không chỉnh phím ảo.
    if (!A.menuOpen && A.game.loaded() && soloSpeedAllowed() && A.pending == App::NONE && !g_pad.editing()) {
        int cur = Engine::get().gameSpeed(); if (cur < 1) cur = 1;
        char lb[8]; snprintf(lb, sizeof lb, "x%d", cur);
        ImGui::SetNextWindowPos(ImVec2(W * .5f, top + 6.f), ImGuiCond_Always, ImVec2(.5f, 0));
        ImGui::SetNextWindowBgAlpha(0.f);
        ImGui::Begin("##spd", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground);
        if (cur > 1 ? ui::orange(lb, ImVec2(62, 42)) : ui::soft(lb, ImVec2(62, 42))) cycleGameSpeed();
        ImGui::End();
    }
#endif
    if (A.pending == App::JOIN_CONNECT || A.pending == App::CREATE_CONNECT || A.pending == App::JOIN_INFO) {
        ImGui::SetNextWindowPos(ImVec2(W / 2.f, H / 2.f), 0, ImVec2(.5f, .5f));
        fitWindowSize(ImVec2(360, 0));
        ImGui::Begin("wait", nullptr, ImGuiWindowFlags_NoDecoration);
        RoomState rs = A.room.room();
        if (auto lg = ui::icon("ui/logo.png")) { ImGui::SetCursorPosX((360 - 56) * .5f); ImGui::Image(lg, ImVec2(56, 56)); }
        const char* t = A.pending == App::CREATE_CONNECT ? "Đang tạo phòng…" : "Đang vào phòng…";
        ImGui::SetCursorPosX((360 - ImGui::CalcTextSize(t).x) * .5f);
        ui::textCol(ui::HEAD, "%s", t);
        if (!rs.code.empty()) {
            std::string s = "Phòng " + rs.code + " · chờ người chơi";
            ImGui::SetCursorPosX((360 - ImGui::CalcTextSize(s.c_str()).x) * .5f);
            ui::textCol(ui::SUB, "%s", s.c_str());
        }
        ImGui::SetCursorPosX((360 - 140) * .5f);
        if (ui::soft("Huỷ", ImVec2(140, 38))) leaveGame();
        ImGui::End();
    }
    if (!A.menuOpen) return;
    bool online = A.game.netActive();
    bool host = !online || A.game.netSlot() == 0;
    bool rep = A.replayOn;
    float mw = std::min(680.f, W - 40.f);
    ImGui::SetNextWindowPos(ImVec2(W / 2.f, top + (H - top) / 2.f), ImGuiCond_Always, ImVec2(.5f, .5f));
    fitWindowSize(ImVec2(mw, 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(mw, 0), ImVec2(mw, H - top - 20));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
    ImGui::Begin("menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar();
    // dải tiêu đề nhỏ
    {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos();
        ui::gradient(dl, wp, ImVec2(wp.x + mw, wp.y + 52), ui::HEAD, ui::HEAD2, 16, ImDrawFlags_RoundCornersTop, true);
        ImGui::PushFont(ui::fontBig());
        std::string t = A.db.title(A.game.set());
        dl->PushClipRect(wp, ImVec2(wp.x + mw - 60, wp.y + 52), true);
        dl->AddText(ImVec2(wp.x + 18, wp.y + 12), IM_COL32_WHITE, t.c_str());
        dl->PopClipRect();
        ImGui::PopFont();
        ImGui::SetCursorScreenPos(ImVec2(wp.x + mw - 52, wp.y + 8));
        if (ui::headButton("##x", ui::icon("menu_icons/resume.png"), "Tiếp tục (Esc)", 36)) A.menuOpen = false;
        ImGui::SetCursorScreenPos(ImVec2(wp.x + 18, wp.y + 66));
    }
    struct It { const char* icon; const char* name; int act; bool on; bool dis; };
    std::vector<It> items = {
        {"menu_icons/resume.png", "Tiếp tục", 0, false, false},
        {"menu_icons/save.png", "Lưu", 1, false, online || rep},
        {"menu_icons/load.png", "Nạp", 2, false, online || rep},
        {"menu_icons/reset.png", "Chơi lại", 3, false, !host || rep},
        {"menu_icons/service.png", "Cài đặt máy", 4, false, !host || rep},
        {"menu_icons/dip.png", "DIP", 5, A.showDip, rep},
        {"menu_icons/cheat.png", "Cheat", 6, A.showCheat, !host || rep},
        {"menu_icons/combo.png", "Phím gộp", 7, A.showCombo, rep},
        {"menu_icons/macro.png", "Macro", 8, A.showMacro, rep},
        {"menu_icons/keymap.png", "Gán phím", 9, g_showKeys, false},
        {"menu_icons/turbo.png", "Auto click", 10, g_showTurbo, rep},
        {"menu_icons/exit.png", "Thoát game", 11, false, false},
    };
#ifdef FBA_IOS
    // "Gán phím" = ánh xạ phím bàn phím / tay cầm 4 người chơi (giống Android); phím gộp / macro là nút trên phím ảo
    for (auto& it : items) if (it.act == 9) it.name = "Ánh xạ phím";
    {   // giống GameMenuPanel Android: chỉ game arcade (FBNeo) có Cheat / DIP / Cài đặt máy;
        // OpenBOR + PS1 giữ ô DIP thành "Tuỳ chọn" (tuỳ chọn lõi), NES / SNES bỏ cả 3
        const bool pak = A.game.pak(), ps1 = A.game.consoleSys() == SYS_PS1;
        const bool arcade = !pak && A.game.consoleSys() == SYS_ARCADE;
        if (!arcade)
            items.erase(std::remove_if(items.begin(), items.end(), [&](const It& it) {
                return it.act == 4 || it.act == 6 || (it.act == 5 && !pak && !ps1);
            }), items.end());
        for (auto& it : items) if (it.act == 5 && (pak || ps1)) it.name = "Tuỳ chọn";   // OpenBOR: chọn engine…; PS1: BIOS, đọc đĩa…
    }
    items.insert(items.end() - 1, It{"menu_icons/pad_edit.png", "Chỉnh phím ảo", 12, false, false});
    if (g_hudProfile) items.insert(items.end() - 1, It{"menu_icons/dip.png", "Trợ lý", 13, g_showHud, false});   // HUD IGS: chỉ game hỗ trợ
#endif
#ifdef FBA_IOS
    const int cols = portrait() ? 4 : 6;
#else
    const int cols = 6;
#endif
    float gap = 10, tw = (mw - 36 - gap * (cols - 1)) / cols;
    int act = -1;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i % cols) ImGui::SameLine(0, gap);
        if (ui::tile(items[i].name, ui::icon(items[i].icon), items[i].name, ImVec2(tw, 92), items[i].on, items[i].dis)) act = items[i].act;
        if (items[i].dis && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", rep ? "Đang xem lại trận" : (online && (items[i].act == 1 || items[i].act == 2) ? "Online không lưu / nạp được" : "Chỉ chủ phòng"));
    }
    switch (act) {
        case 0: A.menuOpen = false; break;
        case 1: doSave(); break;
        case 2: doLoad(); break;
        case 3: doReset(); break;
        case 4: doService(); break;
        case 5: openPanel(P_DIP); break;
        case 6: openPanel(P_CHEAT); break;
        case 7: openPanel(P_COMBO); break;
        case 8: openPanel(P_MACRO); break;
        case 9: openPanel(P_KEYS); break;
        case 10: openPanel(P_TURBO); break;
        case 11: leaveGame(); ImGui::End(); return;
#ifdef FBA_IOS
        case 12: g_pad.setEditing(true); A.menuOpen = false; break;   // kéo thả phím ảo
        case 13: openPanel(P_HUD); break;   // HUD trợ lý IGS
#endif
    }
    {   // tỉ lệ màn hình (F9)
        ImGui::Dummy(ImVec2(0, 2));
        ImGui::AlignTextToFramePadding();
#ifdef FBA_IOS
        // xếp nút chọn xuống dòng khi hết chỗ (iPhone dọc)
        auto radios = [](const char* title, const char* const* names, int n, int cur, auto pick) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(title);
            float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            for (int i = 0; i < n; ++i) {
                float w = ImGui::CalcTextSize(names[i]).x + ImGui::GetFrameHeight() + 14;
                ImGui::SameLine(0, 14);
                if (ImGui::GetCursorScreenPos().x + w > right) ImGui::NewLine();
                if (ImGui::RadioButton(names[i], cur == i)) pick(i);
            }
        };
        radios("Tỉ lệ màn hình:", kAspectNames, 4, A.aspectMode, [](int i) { setAspect(i); });
        static const char* kOrient[] = {"Tự xoay", "Ngang", "Dọc"};
        radios("Xoay màn hình:", kOrient, 3, g_gameOrient, [](int i) {
            g_gameOrient = i; A.cfg.set("game_orient", std::to_string(i)); A.cfg.save(); applyOrientation(); g_padDirty = true;
        });
#else
        ImGui::TextUnformatted("Tỉ lệ màn hình (F9):");
        for (int i = 0; i < 4; ++i) { ImGui::SameLine(0, 14); if (ImGui::RadioButton(kAspectNames[i], A.aspectMode == i)) setAspect(i); }
#endif
    }
#ifdef FBA_IOS
    ImGui::End();
    // iPhone (giống Android): Tuỳ chọn / DIP / Cheat / Phím gộp / Macro / Ánh xạ phím / Auto click mở thành cửa sổ riêng
    // nảy lên giữa màn hình (không nhét dưới menu — xoay ngang bị che), bấm Xong là đóng
    if (A.menuOpen && (A.showCombo || A.showMacro || A.showDip || A.showCheat || g_showKeys || g_showTurbo || g_showHud)) {
        const bool coreOpt = A.game.pak() || A.game.consoleSys() == SYS_PS1;
        const char* title = A.showDip ? (A.game.pak() ? "Tuỳ chọn OpenBOR" : coreOpt ? "Tuỳ chọn PS1" : "DIP switch")
                          : A.showCheat ? "Cheat" : A.showCombo ? "Phím gộp" : A.showMacro ? "Macro" : g_showKeys ? "Ánh xạ phím" : g_showHud ? "Trợ lý IGS" : "Auto click";
        if (!ImGui::IsPopupOpen("##panelpop")) ImGui::OpenPopup("##panelpop");
        float pw = std::min(640.f, W - 20.f), ph = (H - 20.f) * (portrait() ? 0.8f : 0.94f);
        ImGui::SetNextWindowPos(ImVec2(W * .5f, H * .5f), ImGuiCond_Always, ImVec2(.5f, .5f));
        fitWindowSize(ImVec2(pw, ph));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
        if (ImGui::BeginPopupModal("##panelpop", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
            ImGui::PopStyleVar();
            auto close = [] { A.showDip = A.showCheat = A.showCombo = A.showMacro = g_showKeys = g_showTurbo = g_showHud = false; A.waitKey = -1; };
            float cw = ImGui::GetContentRegionAvail().x;
            ImGui::PushFont(ui::fontBig());
            ImGui::AlignTextToFramePadding();
            ui::textCol(ui::HEAD, "%s", title);
            ImGui::PopFont();
            if (A.showCombo) { ImGui::SameLine(cw - 70); if (ui::soft("Hủy", ImVec2(70, 32))) close(); }   // thoát không lưu
            ImGui::Dummy(ImVec2(0, 2));
            const bool comboOnly = A.showCombo;   // bảng phím gộp: lưu xong tự đóng, không cần nút Xong
            ImGui::BeginChild("##ppbody", ImVec2(0, ImGui::GetContentRegionAvail().y - (comboOnly ? 0 : 52)), 0);
            if (A.showCombo) uiCombo();
            if (A.showMacro) uiMacro();
            if (A.showDip || A.showCheat) optionList(A.showDip ? coreOptPrefix() : "fbneo-cheat-", A.showCheat);
            if (g_showKeys) keysCards(ImGui::GetContentRegionAvail().x - 4);
            if (g_showTurbo) uiTurboPanel();
            if (g_showHud) uiHudPanel();
            ImGui::EndChild();
            if (!comboOnly && ui::orange("Xong", ImVec2(cw, 44))) close();
            if (!(A.showCombo || A.showMacro || A.showDip || A.showCheat || g_showKeys || g_showTurbo || g_showHud) || !A.menuOpen) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        } else ImGui::PopStyleVar();
    }
#else
    if (A.menuOpen && (A.showCombo || A.showMacro || A.showDip || A.showCheat || g_showKeys || g_showTurbo)) {
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::BeginChild("panel", ImVec2(0, std::min(470.f, (H - top) * 0.58f)), 0);
        if (A.showCombo) uiCombo();
        if (A.showMacro) uiMacro();
        if (A.showDip || A.showCheat) optionList(A.showDip ? coreOptPrefix() : "fbneo-cheat-", A.showCheat);
        if (g_showKeys) {
            float cw = (ImGui::GetContentRegionAvail().x - 16) / 2;
            ImGui::BeginGroup(); keysCards(cw); ImGui::EndGroup();
            ImGui::SameLine(0, 10);
            ImGui::BeginGroup(); comboKeysCard(cw); ImGui::Dummy(ImVec2(0, 4)); macroKeysCard(cw); ImGui::Dummy(ImVec2(0, 4)); extraKeysCard(cw); ImGui::EndGroup();
        }
        if (g_showTurbo) uiTurboPanel();
        ImGui::EndChild();
    }
    ImGui::End();
#endif
}

// ---- thanh menu trên cùng (giống FBNeo)
static void uiMenuBar() {
    bool playing = A.screen == App::PLAYING;
    bool online = A.game.netActive();
    bool host = !online || A.game.netSlot() == 0;
#ifdef FBA_IOS
    const bool narrow = portrait();   // iPhone dọc: thanh menu gọn, bỏ chữ trạng thái bên phải
#else
    const bool narrow = false;
#endif
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(narrow ? 7.f : 12.f, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(narrow ? 4.f : 10.f, 10));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12);
    if (ImGui::BeginMainMenuBar()) {
        g_menuH = ImGui::GetWindowSize().y;
        {   // logo nhỏ + tên
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 wp = ImGui::GetWindowPos();
            dl->AddRectFilled(ImVec2(wp.x, wp.y + g_menuH - 1), ImVec2(wp.x + ImGui::GetWindowWidth(), wp.y + g_menuH), ui::col(ui::LINE));
        }
        if (ImGui::BeginMenu("Tệp")) {
#ifdef _WIN32
            if (ImGui::MenuItem("Chọn thư mục ROM…")) pickFolder();
#endif
            if (ImGui::MenuItem("Quét lại thư mục game")) { rescan(); toast("Đã quét lại: " + std::to_string(A.roms.size()) + " game"); }
            if (ImGui::MenuItem("Tải ROM từ Drive…")) g_showDriveDl = true;
            ImGui::Separator();
            if (ImGui::MenuItem("Thư viện game", nullptr, A.screen == App::LIBRARY, !playing)) A.screen = App::LIBRARY;
            ImGui::Separator();
            if (ImGui::MenuItem("Thoát", "Alt+F4")) g_quit = true;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Game")) {
            if (!playing) ImGui::MenuItem("(chưa vào game — chọn game ở Thư viện)", nullptr, false, false);
            if (ImGui::MenuItem("Menu trong game", "Esc", A.menuOpen, playing)) A.menuOpen = !A.menuOpen;
            ImGui::Separator();
            if (ImGui::MenuItem("Lưu trạng thái…", nullptr, false, playing && !online)) doSave();
            if (ImGui::MenuItem("Nạp trạng thái…", nullptr, false, playing && !online)) doLoad();
            if (ImGui::MenuItem("Chơi lại", nullptr, false, playing && host)) doReset();
            if (ImGui::MenuItem("Cài đặt máy (Service)", "F2", false, playing && host)) doService();
            ImGui::Separator();
            if (ImGui::MenuItem("DIP…", nullptr, false, playing)) openPanel(P_DIP);
            if (ImGui::MenuItem("Cheat…", nullptr, false, playing && host)) openPanel(P_CHEAT);
            if (ImGui::MenuItem("Phím gộp…", nullptr, false, playing)) openPanel(P_COMBO);
            if (ImGui::MenuItem("Macro…", nullptr, false, playing)) openPanel(P_MACRO);
            ImGui::Separator();
            if (ImGui::MenuItem("Thoát game", nullptr, false, playing)) leaveGame();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Online")) {
            bool on = A.lobby.state() == Lobby::ONLINE;
            if (ImGui::MenuItem("Sảnh chơi online", nullptr, A.screen == App::ONLINE, !playing)) { A.screen = App::ONLINE; g_onlineTab = 0; }
            if (ImGui::MenuItem("Tạo phòng…", nullptr, false, !playing && on)) { A.screen = App::ONLINE; g_onlineTab = 0; g_creating = true; }
            if (ImGui::MenuItem("Chat sảnh", nullptr, false, !playing && on)) { A.screen = App::ONLINE; g_onlineTab = 3; }
            ImGui::Separator();
            if (on) { if (ImGui::MenuItem(("Đăng xuất (" + A.lobby.me().name + ")").c_str(), nullptr, false, !playing)) { A.lobby.close(); A.cfg.set("session", ""); A.cfg.save(); } }
            else if (ImGui::MenuItem("Đăng nhập…", nullptr, false, !playing)) A.screen = App::ONLINE;
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Cài đặt")) {
            if (ImGui::MenuItem("Phím & tay cầm…")) { if (playing) openPanel(P_KEYS); else A.screen = App::SETTINGS; }
            if (ImGui::MenuItem("Tất cả cài đặt…", nullptr, false, !playing)) A.screen = App::SETTINGS;
            ImGui::Separator();
            if (ImGui::MenuItem("Toàn màn hình", "F11", g_fullscreen)) setFullscreen(!g_fullscreen);
            if (ImGui::BeginMenu("Làm mịn hình game")) {
                if (ImGui::MenuItem("Mượt", nullptr, A.smooth != 3)) setSmooth(1);
                if (ImGui::MenuItem("AI nhẹ (tốn CPU hơn)", nullptr, A.smooth == 3)) setSmooth(3);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Tỉ lệ màn hình")) {
                for (int i = 0; i < 4; ++i) if (ImGui::MenuItem(kAspectNames[i], nullptr, A.aspectMode == i)) setAspect(i);
                ImGui::Separator();
                ImGui::TextDisabled("F9: đổi nhanh khi đang chơi");
                ImGui::EndMenu();
            }
            ImGui::SetNextItemWidth(200);
            if (ImGui::SliderInt("##vol", &A.volume, 0, 100, "Âm lượng %d%%")) { A.cfg.set("volume", std::to_string(A.volume)); A.cfg.save(); }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Trợ giúp")) {
            if (ImGui::MenuItem("Hướng dẫn")) g_showHelp = true;
            if (ImGui::MenuItem("Bản vá lỗi")) g_showPatchNotes = true;
            if (ImGui::MenuItem("Giới thiệu FBA Online PC")) g_showAbout = true;
            ImGui::EndMenu();
        }
        // trạng thái bên phải
        std::string st = A.lobby.state() == Lobby::ONLINE ? "● " + A.lobby.me().name : "○ chưa đăng nhập";
        float tw = ImGui::CalcTextSize(st.c_str()).x;
        if (!narrow) {
            ImGui::SameLine(ImGui::GetWindowWidth() - tw - 20);
            ui::textCol(A.lobby.state() == Lobby::ONLINE ? ui::OK : ui::SUB, "%s", st.c_str());
        }
        ImGui::EndMainMenuBar();
    }
    ImGui::PopStyleVar(3);
}

/** Nội dung trang "BanVa" (dùng cho bảng "Bản vá lỗi" và "Bản vá đã được áp dụng"). extra = dòng báo thêm (lỗi mạng…). */
static void patchNotesBody(const char* extra) {
    bool cached = false;
    auto st = A.patches.notesState();
    auto items = A.patches.notes(&cached);
    if (extra) ui::subText("%s", extra);
    if (st == Patches::NOTES_LOADING && !cached) ui::subText("Đang tải…");
    if (st == Patches::NOTES_FAIL)
        ui::subText(cached ? "Không kết nối được máy chủ — đang hiện nội dung lần trước." : "Không kết nối được máy chủ.");
    ImGui::BeginChild("##pn", ImVec2(0, std::min(420.f, std::max(60.f, 40.f + 60.f * items.size()))), false);
    if (cached && items.empty()) ui::subText("Chưa có thông tin bản vá.");
    ImGui::PushTextWrapPos();
    for (size_t i = 0; i < items.size(); ++i) {
        if (i) ImGui::Dummy(ImVec2(0, 8));
        if (!items[i].title.empty()) ui::textCol(ui::HEAD, "%s", items[i].title.c_str());
        if (!items[i].text.empty()) ImGui::TextUnformatted(items[i].text.c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    ImGui::Dummy(ImVec2(0, 4));
}

static void uiDialogs() {
    if (g_showAbout) { ImGui::OpenPopup("Giới thiệu"); g_showAbout = false; }
    fitWindowSize(ImVec2(500, 0));
    if (ImGui::BeginPopupModal("Giới thiệu", nullptr, ImGuiWindowFlags_NoResize)) {
        float cw = ImGui::GetContentRegionAvail().x;
        if (auto lg = ui::icon("ui/logo.png")) { ImGui::SetCursorPosX((cw - 80) * .5f + 16); ImGui::Image(lg, ImVec2(80, 80)); }
        ImGui::PushFont(ui::fontBig());
        #ifdef FBA_IOS
        std::string t = std::string("iFba Online ") + APP_VERSION;
#else
        std::string t = std::string("FBA Online PC ") + APP_VERSION;
#endif
        ImGui::SetCursorPosX((cw - ImGui::CalcTextSize(t.c_str()).x) * .5f + 16);
        ui::textCol(ui::HEAD, "%s", t.c_str());
        ImGui::PopFont();
        ui::subText("Chơi game arcade (lõi FBNeo) trên máy tính và đấu online chung phòng với app FBA Online trên điện thoại — cùng tài khoản, cùng máy chủ.");
        static bool qr = false;
        if (qr) if (auto q = ui::icon("ui/donate_qr.png")) { ImGui::SetCursorPosX((cw - 240) * .5f + 16); ImGui::Image(q, ImVec2(240, 240)); }
        float bw = (cw - 10) / 2;
        if (ui::pill(qr ? "Ẩn mã ủng hộ" : "Ủng hộ tác giả", ui::YELLOW, ui::ON_ACCENT, ImVec2(bw, 40), 0, ui::icon("ui/m_donate.png"))) qr = !qr;
        ImGui::SameLine();
        if (ui::orange("Đóng", ImVec2(bw, 40))) { qr = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    // ---- Bản vá lỗi: nội dung trang "BanVa" trên Sheet (gõ gì hiện nấy) + nút kiểm tra bản vá ngay ----
    static bool pnSyncing = false, pnSyncFail = false;
    if (g_showPatchNotes) { ImGui::OpenPopup("Bản vá lỗi"); g_showPatchNotes = false; pnSyncFail = false; A.patches.fetchNotes(); }
    fitWindowSize(ImVec2(560, 0));
    if (ImGui::BeginPopupModal("Bản vá lỗi", nullptr, ImGuiWindowFlags_NoResize)) {
        float cw = ImGui::GetContentRegionAvail().x;
        patchNotesBody(pnSyncFail ? "Không kết nối được máy chủ bản vá, thử lại sau." : nullptr);
        float bw = (cw - 10) / 2;
        if (pnSyncing && !A.patches.running()) {
            // không hiện dòng báo nhỏ: làm mới luôn nội dung trang BanVa (chỉ báo khi lỗi mạng)
            pnSyncing = false;
            pnSyncFail = A.patches.lastResult() < 0;
            A.patches.fetchNotes();
        }
        if (ui::orange(pnSyncing ? "Đang kiểm tra…" : "Kiểm tra bản vá ngay", ImVec2(bw, 40)) && !pnSyncing) { A.patches.sync(true); pnSyncing = true; }
        ImGui::SameLine();
        if (ui::soft("Đóng", ImVec2(bw, 40))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (g_showHelp) { ImGui::OpenPopup("Hướng dẫn"); g_showHelp = false; }
    fitWindowSize(ImVec2(560, 0));
    if (ImGui::BeginPopupModal("Hướng dẫn", nullptr, ImGuiWindowFlags_NoResize)) {
        auto line = [](const char* k, const char* v) { ui::textCol(ui::HEAD, "%s", k); ImGui::SameLine(150); ImGui::PushTextWrapPos(); ImGui::TextUnformatted(v); ImGui::PopTextWrapPos(); };
        line("Thư mục game", "Tệp → Chọn thư mục ROM… (cùng bộ ROM .zip với điện thoại, có neogeo.zip, pgm.zip…)");
        line("Chơi", "Bấm thẻ game để xem thông tin, nút Chơi hoặc bấm đúp để vào ngay.");
        line("Online", "Thanh cam CHƠI ONLINE → đăng nhập tài khoản app điện thoại → Tạo phòng / Vào / Xem.");
        line("Phím", "Mũi tên = di chuyển, Z X C V A S = nút A–F, 5 = bỏ xu, 1 = bắt đầu. Đổi trong Cài đặt.");
        line("Trong game", "Esc = menu, F2 = cài đặt máy, F11 = toàn màn hình.");
        line("Thiếu ROM", "Tự tải từ thư mục Drive (cả game gốc, BIOS).");
        ImGui::Dummy(ImVec2(0, 4));
        if (ui::orange("Đã hiểu", ImVec2(-1, 40))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (g_showDriveDl) { ImGui::OpenPopup("Tải ROM từ Drive"); g_showDriveDl = false; }
    fitWindowSize(ImVec2(440, 0));
    if (ImGui::BeginPopupModal("Tải ROM từ Drive", nullptr, ImGuiWindowFlags_NoResize)) {
        static char buf[64] = "";
        ui::subText("Gõ tên file zip (vd kof98). App tự tải kèm game gốc / BIOS nếu thiếu.");
        float cw = ImGui::GetContentRegionAvail().x;
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        bool go = ui::input("##dl2", "tên ROM", buf, sizeof buf, cw, ImGuiInputTextFlags_EnterReturnsTrue);
        if ((ui::orange("⬇  Tải", ImVec2((cw - 10) / 2, 40)) || go) && trim(buf).size()) { openDriveDownload(buf); buf[0] = 0; ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ui::soft("Đóng", ImVec2((cw - 10) / 2, 40))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

// ---------------------------------------------------------------- main
#ifdef FBA_IOS
#include <sys/mman.h>
/** Giữ vùng địa chỉ OpenBOR sớm; ưu tiên mức lớn nhất trong danh sách, chưa cấp RAM vật lý. */
static void reserveOpenborArena() {
    unsetenv("ANYBOR_IOS_ARENA");
    for (unsigned mb : {1536u, 1024u, 768u, 512u, 384u}) {
        const size_t sz = (size_t)mb << 20;
        void* p = mmap(nullptr, sz, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
        if (p == MAP_FAILED) continue;
        char b[64];
        snprintf(b, sizeof b, "%llx:%llu", (unsigned long long)(uintptr_t)p, (unsigned long long)sz);
        if (setenv("ANYBOR_IOS_ARENA", b, 1) != 0) { munmap(p, sz); return; }
        fprintf(stderr, "[OpenBOR] Reserved %u MB address space at %p\n", mb, p);
        return;
    }
    fprintf(stderr, "[OpenBOR] Early arena reservation failed (384–1536 MB)\n");
}
#endif

int main(int, char**) {
#ifdef FBA_IOS
    reserveOpenborArena();   // việc đầu tiên, trước khi SDL / lõi FBNeo chiếm bộ nhớ
#endif
#ifdef _WIN32
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);   // hộp thoại chọn thư mục cần COM
    SetProcessDPIAware();
#endif
    netInit();
#ifdef FBA_IOS
    signal(SIGPIPE, SIG_IGN);   // ghi vào socket đã đóng: iOS mặc định tắt app
    A.base = docsDir();   // Documents: ROM, save, cài đặt (hiện trong ứng dụng Tệp); tài nguyên đi kèm ở exeDir()
#else
    A.base = exeDir();
#endif
    if (!dataInit(joinPath(A.base, "data"))) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FBA Online", "File FbaOnline.exe bị hỏng hoặc đã bị sửa đổi.\nHãy tải lại bản chính thức.", nullptr);
        return 1;
    }
    A.cfg.load(joinPath(A.base, "fbapc.ini"));
    A.db.load(joinPath(joinPath(A.base, "data"), "games.tsv"));
    A.game.setDb(&A.db);
#if defined(FBA_IOS)
    A.paths.core = joinPath(joinPath(joinPath(exeDir(), "Frameworks"), "fbneo_libretro.framework"), "fbneo_libretro");
#elif defined(_WIN32)
    A.paths.core = joinPath(joinPath(A.base, "cores"), "fbneo_libretro.dll");
#else
    A.paths.core = joinPath(joinPath(A.base, "cores"), "fbneo_libretro.so");
#endif
#if defined(FBA_IOS)
    A.paths.openborCore = joinPath(joinPath(joinPath(exeDir(), "Frameworks"), "anybor_libretro.framework"), "anybor_libretro");
    A.paths.nesCore = joinPath(joinPath(joinPath(exeDir(), "Frameworks"), "fceumm_libretro.framework"), "fceumm_libretro");
    A.paths.snesCore = joinPath(joinPath(joinPath(exeDir(), "Frameworks"), "snes9x_libretro.framework"), "snes9x_libretro");
    A.paths.ps1Core = joinPath(joinPath(joinPath(exeDir(), "Frameworks"), "pcsx_rearmed_libretro.framework"), "pcsx_rearmed_libretro");
    A.paths.coreFbao = joinPath(joinPath(joinPath(exeDir(), "Frameworks"), "fbao_libretro.framework"), "fbao_libretro");   // lõi FBAO (khoá IGW) — chơi một mình
#endif
    A.paths.system = joinPath(A.base, "system");
    A.paths.saves = joinPath(A.base, "saves");
#ifdef FBA_IOS
    g_skins.setCacheDir(joinPath(joinPath(A.base, "cache"), "skinstore"));
    g_skins.refresh(CONFIG_URL);   // tải sẵn danh sách + ảnh xem trước skin máy chủ (như Android prefetch)
#endif
    A.paths.romDir = A.cfg.get("rom_dir", joinPath(A.base, "roms"));
    makeDirs(A.paths.system); makeDirs(A.paths.saves); makeDirs(A.paths.romDir);
    makeDirs(joinPath(A.paths.romDir, "romdata"));   // RomData người dùng chép vào / tải kèm ROM (giải nén lần đầu cũng có sẵn)
    makeDirs(joinPath(A.base, "cheats"));
    std::string srv = A.cfg.get("server", "103.28.35.1:7777");
    strncpy(A.server, srv.c_str(), sizeof A.server - 1);
    strncpy(A.user, A.cfg.get("user").c_str(), sizeof A.user - 1);
    loadKeys();
    loadExtraKeys();
    A.smooth = A.cfg.get("smooth", "1") == "3" ? 3 : 1;   // chỉ còn Mượt / AI nhẹ (giống app Android)
    A.aspectMode = std::max(0, std::min(3, atoi(A.cfg.get("aspect", "0").c_str())));
    A.hudHp = A.cfg.get("hud_hp", "1") != "0";       // HUD trợ lý IGS (mặc định bật)
    A.hudDmg = A.cfg.get("hud_dmg", "1") != "0";
    A.hudItem = A.cfg.get("hud_item", "1") != "0";
    A.voiceOn = A.cfg.get("voice_on", "1") != "0";
    A.voiceVolume = std::max(0, std::min(200, atoi(A.cfg.get("voice_volume", "100").c_str())));
    A.turboMode = atoi(A.cfg.get("turboMode", "0").c_str());
    A.turboSpeed = atoi(A.cfg.get("turboSpeed", "80").c_str());
    A.turboButtons = (uint32_t)strtoul(A.cfg.get("turboButtons", "0").c_str(), nullptr, 10);
    A.turboOn = A.cfg.get("turboOn", "0") == "1";
    A.volume = std::max(0, std::min(100, atoi(A.cfg.get("volume", "100").c_str())));
    rescan();
#ifdef FBA_IOS
    g_padAlpha = std::max(20, std::min(100, atoi(A.cfg.get("pad_alpha", "75").c_str()))) / 100.f;
    g_padSize = std::max(60, std::min(160, atoi(A.cfg.get("pad_size", "100").c_str()))) / 100.f;
    g_padSkin = A.cfg.get("pad_skin", "skin_fbaonline");
    g_padHideWithController = A.cfg.get("pad_hide_ctrl", "1") == "1";
    makeDirs(joinPath(A.base, "skins"));
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "Portrait");   // danh sách game / online / cài đặt: dọc (giống Android); vào game => applyOrientation
    g_gameOrient = std::max(0, std::min(2, atoi(A.cfg.get("game_orient", "1").c_str())));
    SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");
    g_fullscreen = true;   // trong game không có thanh menu
#endif

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) return 1;
    SDL_SetHint(SDL_HINT_IME_SHOW_UI, "1");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
#if defined(FBA_IOS_SIM)
    SDL_Window* win = SDL_CreateWindow("FBA Online (thử iOS)", 0, 0, getenv("FBA_SIM_W") ? atoi(getenv("FBA_SIM_W")) : 1688,
                                       getenv("FBA_SIM_H") ? atoi(getenv("FBA_SIM_H")) : 780, 0);
#elif defined(FBA_IOS)
    SDL_Window* win = SDL_CreateWindow("FBA Online", 0, 0, 0, 0, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_BORDERLESS | SDL_WINDOW_RESIZABLE);
#else
    SDL_Window* win = SDL_CreateWindow("FBA Online PC", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 760,
                                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
#endif
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    g_win = win;
    {   // icon cửa sổ / thanh tác vụ (file .exe có icon riêng trong res/app.rc)
        std::string b = readFile(joinPath(joinPath(joinPath(A.base, "data"), "ui"), "app_icon.png"));
        int w = 0, h = 0;
        if (unsigned char* px = b.empty() ? nullptr : ui::decodeImage(b, &w, &h)) {
            if (SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(px, w, h, 32, w * 4, SDL_PIXELFORMAT_RGBA32)) { SDL_SetWindowIcon(win, s); SDL_FreeSurface(s); }
            ui::freeImage(px);
        }
    }
    float fontDensity = 1.f;
#ifdef FBA_IOS
    {   // chữ vẽ sẵn đúng độ phân giải thật (dọc: ~ cạnh ngắn / 430 điểm ảo) thay vì vẽ nhỏ rồi phóng to => hết mờ / thô
        int ow = 0, oh = 0; SDL_GetRendererOutputSize(ren, &ow, &oh);
        fontDensity = std::min(ow, oh) / 430.f;
    }
#endif
    ui::setup(ren, joinPath(A.base, "data"), fontDensity);
#ifdef FBA_IOS
    g_ren = ren;
    padReloadSkin();
#endif
    ui::avatarInit(joinPath(joinPath(A.base, "cache"), "avatars"));
    ui::avatarSetFetcher([](const std::string& id) {
        if (A.lobby.online()) A.lobby.requestAvatar(id);
        else if (A.game.netActive()) { Writer w; w.str(id); A.game.netSend(Proto::AVATAR_GET, w.b); }
    });
    A.patches.init(A.base, &A.cfg);
    A.paths.patchCheats = A.patches.cheatDir();
    RomMatch::setIndexFiles(joinPath(A.patches.dir(), "romindex.bin"), joinPath(joinPath(A.base, "data"), "romindex.bin"));
    if (!A.patches.core().empty()) A.paths.core = A.patches.core();   // lõi vá (cùng bản với Android)
    A.patches.sync();
    checkUpdate();
    ImGui_ImplSDL2_InitForSDLRenderer(win, ren);
    ImGui_ImplSDLRenderer2_Init(ren);

#ifdef FBA_IOS_SIM
    if (const char* ap = getenv("FBA_SIM_AUTOPLAY")) for (auto& r : A.roms) if (r.set == ap) { playOffline(r); break; }
    if (const char* inf = getenv("FBA_SIM_INFO")) for (auto& r : A.roms) if (r.set == inf) { g_info = r; g_infoOpen = true; break; }
    if (getenv("FBA_SIM_SETTINGS")) A.screen = App::SETTINGS;
    if (getenv("FBA_SIM_ONLINE")) A.screen = App::ONLINE;
#endif
    // tự đăng nhập bằng phiên đã lưu
    if (!A.cfg.get("session").empty()) A.lobby.login(A.server, Proto::AUTH_SESSION, A.cfg.get("session"));

    while (!g_quit) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
#ifdef FBA_IOS
            // chạy nền: chơi một mình thì tạm dừng, lưu cài đặt
            if (ev.type == SDL_APP_WILLENTERBACKGROUND) {
                A.cfg.save();
                if (A.screen == App::PLAYING && !A.game.netActive()) Engine::get().setPaused(true);
                g_pad.releaseAll();
            }
            if (ev.type == SDL_APP_DIDENTERFOREGROUND && A.screen == App::PLAYING && !A.game.netActive() && !A.menuOpen) Engine::get().setPaused(false);
            bool padLive = A.screen == App::PLAYING && !A.menuOpen && !g_chatInput;
            if (ev.type == SDL_FINGERDOWN || ev.type == SDL_FINGERMOTION || ev.type == SDL_FINGERUP) {
                ImVec2 ds = ImGui::GetIO().DisplaySize;
                float vx = ev.tfinger.x * ds.x, vy = ev.tfinger.y * ds.y;
                if (ev.type == SDL_FINGERDOWN && !g_fingerDown) { g_fingerDown = true; g_fingerId = ev.tfinger.fingerId; }
                if (g_fingerDown && ev.tfinger.fingerId == g_fingerId) { g_fingerY = vy; if (ev.type == SDL_FINGERUP) g_fingerDown = false; }
                bool onPanel = g_pad.editing() && vx >= g_editPanel.x && vx <= g_editPanel.z && vy >= g_editPanel.y && vy <= g_editPanel.w;
                if (padLive && !(onPanel && ev.type == SDL_FINGERDOWN)) g_pad.handle(ev);
                continue;   // ImGui nhận chạm qua chuột giả lập của SDL
            }
            if (ev.type == SDL_MOUSEBUTTONDOWN || ev.type == SDL_MOUSEBUTTONUP || ev.type == SDL_MOUSEMOTION) {
                int mx = ev.type == SDL_MOUSEMOTION ? ev.motion.x : ev.button.x, my = ev.type == SDL_MOUSEMOTION ? ev.motion.y : ev.button.y;
                if (ev.type == SDL_MOUSEBUTTONDOWN && padLive) {
                    float sx = 1.f; { int ow, oh, ww, wh; SDL_GetRendererOutputSize(g_ren, &ow, &oh); SDL_GetWindowSize(g_win, &ww, &wh); if (ww > 0) sx = (float)ow / ww; }
                    float vx = mx / g_uiScale, vy = my / g_uiScale;
                    bool onPanel = g_pad.editing() && vx >= g_editPanel.x && vx <= g_editPanel.z && vy >= g_editPanel.y && vy <= g_editPanel.w;
                    g_mouseSwallow = !onPanel && g_pad.hit(mx * sx, my * sx);
                }
                bool swallow = g_mouseSwallow;
                if (ev.type == SDL_MOUSEBUTTONUP) g_mouseSwallow = false;
                if (swallow) continue;
                // toạ độ cửa sổ -> giao diện ảo
                if (ev.type == SDL_MOUSEMOTION) { ev.motion.x = (int)(mx / g_uiScale); ev.motion.y = (int)(my / g_uiScale); ev.motion.xrel = (int)(ev.motion.xrel / g_uiScale); ev.motion.yrel = (int)(ev.motion.yrel / g_uiScale); }
                else { ev.button.x = (int)(mx / g_uiScale); ev.button.y = (int)(my / g_uiScale); }
            }
#endif
            ImGui_ImplSDL2_ProcessEvent(&ev);
            if (ev.type == SDL_QUIT) g_quit = true;
            if (ev.type == SDL_CONTROLLERDEVICEADDED) { if (auto* c = SDL_GameControllerOpen(ev.cdevice.which)) A.pads.push_back(c); }
            if (ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                for (size_t i = 0; i < A.pads.size(); ++i)
                    if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(A.pads[i])) == ev.cdevice.which) { SDL_GameControllerClose(A.pads[i]); A.pads.erase(A.pads.begin() + i); break; }
            }
            if (ev.type == SDL_CONTROLLERBUTTONDOWN && A.waitKey >= 0 && (A.waitKey < 100 || (A.waitKey >= 1100 && A.waitKey < 1400))) {
                int code = PAD_CODE + ev.cbutton.button;   // gán nút tay cầm cho nút điều khiển
                if (A.waitKey < 100) A.keys[0][A.waitKey] = code;
                else A.keys[A.waitKey / 100 - 10][A.waitKey % 100] = code;
                A.waitKey = -1; saveKeys(); continue;
            }
            if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                if (A.waitKey >= 0) {
                    int sc = ev.key.keysym.sym == SDLK_BACKSPACE ? 0 : ev.key.keysym.scancode;   // Backspace = bỏ gán
                    if (A.waitKey < 100) A.keys[0][A.waitKey] = sc;
                    else if (A.waitKey >= 1100 && A.waitKey < 1400) A.keys[A.waitKey / 100 - 10][A.waitKey % 100] = sc;
                    else if (A.waitKey < 200) A.comboKeys[A.waitKey - 100] = sc;
                    else if (A.waitKey < 300) A.macroKeys[A.waitKey - 200] = sc;
                    else if (A.waitKey == 300) A.voiceKey = sc;
                    else if (A.waitKey == 301) A.turboKey = sc;
                    A.waitKey = -1; saveKeys(); continue;
                }
                bool typing = ImGui::GetIO().WantTextInput || g_chatInput;
                int scn = ev.key.keysym.scancode;
                if (A.screen == App::PLAYING && !A.menuOpen && !typing && !A.replayOn) {
                    for (int i = 0; i < MACRO_MAX; ++i) if (A.macroKeys[i] > 0 && scn == A.macroKeys[i]) runMacro(i);
                    if (A.voiceKey > 0 && scn == A.voiceKey) setTalk(true);
                    if (A.turboKey > 0 && scn == A.turboKey) {
                        if (A.turboMode != 1) toast("Auto click: chọn kiểu \"Công tắc\" trong menu (Esc → Auto click)");
                        else { A.turboOn = !A.turboOn; saveTurbo(); toast(A.turboOn ? "Auto click: BẬT" : "Auto click: tắt"); }
                    }
                    if (A.game.netActive() && (ev.key.keysym.sym == SDLK_RETURN || ev.key.keysym.sym == SDLK_KP_ENTER)) g_chatInput = true;
                    if (A.game.netActive() && ev.key.keysym.sym == SDLK_TAB) g_roomPanel = !g_roomPanel;
                }
                if (ev.key.keysym.sym == SDLK_F11) setFullscreen(!g_fullscreen);
                if (A.screen == App::PLAYING && !typing) {
                    if (ev.key.keysym.sym == SDLK_ESCAPE) A.menuOpen = !A.menuOpen;
                    if (ev.key.keysym.sym == SDLK_F2 && !A.replayOn) doService();
                    if (ev.key.keysym.sym == SDLK_F4) cycleGameSpeed();   // tăng tốc (bàn phím ngoài) — trên màn hình có nút ảo
                    if (ev.key.keysym.sym == SDLK_F9) { setAspect((A.aspectMode + 1) % 4); toast(std::string("Tỉ lệ màn hình: ") + kAspectNames[A.aspectMode]); }
                }
            }
            if (ev.type == SDL_KEYUP && A.voiceKey > 0 && ev.key.keysym.scancode == A.voiceKey && !g_micMouse) setTalk(false);
            if (ev.type == SDL_CONTROLLERBUTTONDOWN && ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE && A.screen == App::PLAYING) A.menuOpen = !A.menuOpen;
        }
        tickOnline();
        {   // tải ROM xong
            bool ok; std::string err;
            if (A.fetch.takeResult(ok, err)) {
                rescan();
                auto then = A.afterFetch; A.afterFetch = nullptr;
                if (ok) { if (then) then(); }
                else if (err != "Đã huỷ") A.modalMsg = "Không tải tự động được ROM.\n" + err;
            }
        }
        // phím vào game (không nhận khi menu mở / đang gõ chữ)
        if (A.screen == App::PLAYING && A.game.loaded()) {
            {
                uint32_t in4[4] = {0, 0, 0, 0};
                if (!A.menuOpen && !g_chatInput) readInputs(in4);
                A.game.setInputs(in4);
            }
            // chơi một mình: mở menu thì tạm dừng game (online không dừng được vì cả phòng chạy chung)
            static bool pausedByMenu = false;
            bool want = A.menuOpen && !A.game.netActive() && A.pending == App::NONE && !A.replayOn;
            if (want != pausedByMenu) { Engine::get().setPaused(want); pausedByMenu = want; }
        }
        if (A.screen == App::PLAYING && Engine::get().shutdownRequested()) leaveGame();
        // ảnh đại diện về (sảnh / phòng), trận đấu tải xong
        for (auto& a : A.lobby.takeAvatars()) ui::avatarFeed(a.first, a.second);
        ui::avatarPump();
        {
            std::string path, err;
            if (A.cloud.takeFetched(path, err)) {
                if (path.empty()) A.modalMsg = "Không tải được trận đấu.\n" + err;
                else playReplay(path, A.repExport);
            }
        }

        ImGui_ImplSDLRenderer2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
#ifdef FBA_IOS
        {   // màn hình ảo phải đặt TRƯỚC NewFrame
            int ww, wh, ow, oh; SDL_GetWindowSize(win, &ww, &wh); SDL_GetRendererOutputSize(ren, &ow, &oh);
            float us = uiScaleFor(ww, wh);
            ImGuiIO& io = ImGui::GetIO();
            io.DisplaySize = ImVec2(std::round(ww / us), std::round(wh / us));
            io.DisplayFramebufferScale = ImVec2(ow / io.DisplaySize.x, oh / io.DisplaySize.y);
        }
#endif
        ImGui::NewFrame();
#ifdef FBA_IOS
        touchScroll();
        {   // thả tay xong: đưa con trỏ ảo ra ngoài màn hình (khung sau), để cảm ứng không bị "rê chuột" làm sáng nút / hàng ở vị trí cũ
            static bool leavePending = false;
            if (leavePending) { ImGui::GetIO().AddMousePosEvent(-FLT_MAX, -FLT_MAX); leavePending = false; }
            if (ImGui::GetIO().MouseReleased[0]) leavePending = true;
        }
#endif
        int W, H;
        SDL_GetRendererOutputSize(ren, &W, &H);
        float sc = 1.0f;
        { int ww, wh; SDL_GetWindowSize(win, &ww, &wh); if (ww > 0) sc = (float)W / ww; W = ww; H = wh; }
#ifdef FBA_IOS
        {   // giao diện thiết kế cho cửa sổ PC: vẽ trên màn hình ảo cao ~600 điểm rồi thu nhỏ vừa điện thoại
            float pxW = W * sc, pxH = H * sc;
            g_uiScale = uiScaleFor(W, H);
            W = (int)std::lround(W / g_uiScale); H = (int)std::lround(H / g_uiScale);
            sc = pxW / W;
            ImGuiIO& io = ImGui::GetIO();
            io.DisplaySize = ImVec2((float)W, (float)H);
            io.DisplayFramebufferScale = ImVec2(sc, sc);
            (void)pxH;
            {   // dọc: chừa vùng tai thỏ / Dynamic Island phía trên (thanh menu + màn hình bắt đầu bên dưới)
                float st = 0, sl = 0, sb = 0, sr = 0;
                iosSafeInsets(st, sl, sb, sr);
                g_topInset = H > W ? std::round(st / g_uiScale) : 0;
                ((ImGuiViewportP*)ImGui::GetMainViewport())->BuildWorkInsetMin.y = g_topInset;
            }
            // bàn phím ảo của iOS theo ô nhập chữ
            static bool kb = false;
            if (io.WantTextInput != kb) { kb = io.WantTextInput; if (kb) SDL_StartTextInput(); else SDL_StopTextInput(); }
            if (A.screen == App::PLAYING && !A.menuOpen) {   // chữ trên nút gộp (skin không có ảnh riêng) + nút macro: vẽ bằng ImGui (toạ độ giao diện = điểm ảnh / sc)
                ImDrawList* fg = ImGui::GetBackgroundDrawList();   // dưới mọi cửa sổ ImGui (bảng, hộp thoại)
                ImFont* font = ui::fontSmall();   // không PushFont: chưa có cửa sổ ImGui nào đang mở ở đây
                for (auto& l : g_pad.labels()) {
                    std::string t = l.text.size() > 12 ? l.text.substr(0, 12) : l.text;
                    ImVec2 ts = font->CalcTextSizeA(font->FontSize, FLT_MAX, 0, t.c_str());
                    float fs = std::min(1.f, (l.r * 1.6f / sc) / std::max(1.f, ts.x));
                    float size = font->FontSize * fs;
                    ImVec2 p(l.x / sc - ts.x * fs * .5f, l.y / sc - ts.y * fs * .5f);
                    fg->AddText(font, size, ImVec2(p.x + 1, p.y + 1), IM_COL32(0, 0, 0, (int)(160 * g_padAlpha)), t.c_str());
                    fg->AddText(font, size, p, IM_COL32(255, 255, 255, (int)(255 * std::min(1.f, g_padAlpha + (l.down ? .3f : .1f)))), t.c_str());
                }
            }
            // nút một lần trên phím ảo
            if (A.screen == App::PLAYING) {
                if (g_pad.takeTap(TouchPad::MENU)) A.menuOpen = !A.menuOpen;
                if (g_pad.takeTap(TouchPad::PLAYER) && A.game.netActive()) { std::string e = A.game.requestSlotSwitch(); if (!e.empty()) toast(e); }
                for (int i = 0; i < TouchPad::MACROS; ++i) if (g_pad.takeTap((TouchPad::Id)(TouchPad::MACRO_0 + i))) runMacro(i);
                if (g_pad.takeTap(TouchPad::TURBO)) {
                    if (A.turboMode != 1) toast("Auto click: chọn kiểu \"Công tắc\" trong Menu → Auto click");
                    else { A.turboOn = !A.turboOn; saveTurbo(); toast(A.turboOn ? "Auto click: BẬT" : "Auto click: tắt"); }
                }
            }
            // chỉnh phím ảo: thanh công cụ giữa trên (giống Android: Hoàn tác, Mặc định, cỡ nút đang chọn, độ rõ, Xong)
            if (!g_pad.editing()) g_editPanel = ImVec4(0, 0, 0, 0);
            if (A.screen == App::PLAYING && g_pad.editing()) {
                static bool pausedEdit = false;
                if (!pausedEdit && !A.game.netActive()) { Engine::get().setPaused(true); pausedEdit = true; }
                // bảng chỉnh giống Android: thanh tiêu đề giữ-kéo để dời cả bảng, nút Thu gọn / Mở
                static ImVec2 pos(-1, -1);
                static bool folded = false;
                const float pw = 330;
                if (pos.x < 0) pos = ImVec2((W - pw) * .5f, 10);
                ImGui::SetNextWindowPos(pos);
                fitWindowSize(ImVec2(pw, 0));
                ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::vcol(ui::WHITE, 0.94f));
                ImGui::PushStyleColor(ImGuiCol_Border, ui::vcol(0x2AA9C9));
                ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2);
                ImGui::Begin("padedit", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize);
                { ImVec2 wp = ImGui::GetWindowPos(), wsz = ImGui::GetWindowSize(); g_editPanel = ImVec4(wp.x, wp.y, wp.x + wsz.x, wp.y + wsz.y); }
                float cw = ImGui::GetContentRegionAvail().x;
                {   // thanh tiêu đề
                    ImVec2 p0 = ImGui::GetCursorScreenPos();
                    float hh = 34, fw = 96;
                    ImDrawList* dl = ImGui::GetWindowDrawList();
                    dl->AddRectFilled(p0, ImVec2(p0.x + cw, p0.y + hh), ui::col(0xEAF6FA), 10);
                    ImGui::InvisibleButton("##drag", ImVec2(cw - fw, hh));
                    if (ImGui::IsItemActive()) {
                        ImVec2 d = ImGui::GetIO().MouseDelta;
                        float wh = ImGui::GetWindowHeight();
                        pos.x = std::max(0.f, std::min(W - pw, pos.x + d.x));
                        pos.y = std::max(0.f, std::min(H - wh, pos.y + d.y));
                    }
                    dl->AddText(ImVec2(p0.x + 10, p0.y + (hh - ImGui::GetFontSize()) * .5f), ui::col(ui::HEAD), "✥  Giữ kéo để dời bảng");
                    ImGui::SameLine(0, 0);
                    ImGui::PushStyleColor(ImGuiCol_Button, 0); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::vcol(0x2AA9C9, .15f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ui::vcol(ui::HEAD));
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
                    if (ImGui::Button(folded ? "Mở ›" : "Thu gọn", ImVec2(fw, hh))) folded = !folded;
                    ImGui::PopStyleVar();
                    ImGui::PopStyleColor(3);
                }
                if (!folded) {
                    ImGui::Dummy(ImVec2(0, 2));
                    ui::subText(g_pad.hasSelection() ? ("Đang chọn: " + g_pad.selectedName()).c_str() : "Kéo nút để di chuyển · chạm để chọn một nút");
                    int sz = (int)std::lround(g_pad.selectedScale() * 100);
                    ImGui::TextUnformatted(g_pad.hasSelection() ? ("Cỡ nút: " + std::to_string(sz) + "%").c_str() : "Cỡ nút: (chọn một nút)");
                    if (!g_pad.hasSelection()) ImGui::BeginDisabled();
                    ImGui::SetNextItemWidth(-1);
                    static bool sizing = false;
                    if (ImGui::SliderInt("##psz", &sz, 40, 250, "")) { if (!sizing) { g_pad.pushUndo(); sizing = true; } g_pad.setSelectedScale(sz / 100.f); }
                    if (!ImGui::IsItemActive()) sizing = false;
                    if (!g_pad.hasSelection()) ImGui::EndDisabled();
                    int al = (int)std::lround(g_padAlpha * 100);
                    ImGui::Text("Độ mờ phím: %d%%", al);
                    ImGui::SetNextItemWidth(-1);
                    if (ImGui::SliderInt("##pal", &al, 5, 100, "")) { g_padAlpha = al / 100.f; padSaveCfg(); }
                    float bw = (cw - 8) / 2;
                    std::string ut = "↶  Hoàn tác" + (g_pad.undoCount() ? " (" + std::to_string(g_pad.undoCount()) + ")" : std::string());
                    if (g_pad.undoCount() == 0) ImGui::BeginDisabled();
                    if (ui::soft(ut.c_str(), ImVec2(bw, 38))) { g_pad.undo(); toast("Đã hoàn tác"); }
                    if (g_pad.undoCount() == 0) ImGui::EndDisabled();
                    ImGui::SameLine(0, 8);
                    if (ui::soft("Mặc định", ImVec2(bw, 38))) g_pad.resetLayout();
                    ui::subText(padLayoutIsOwn(portrait()) ? "Game này đang dùng bố cục riêng." : "Game này đang dùng bố cục chung.");
                    int saveAs = -1;   // 1 = riêng game này, 0 = tất cả game
                    if (ui::orange("Lưu cho game này", ImVec2(cw, 40))) saveAs = 1;
                    if (ui::orange("Lưu cho tất cả game", ImVec2(cw, 40))) saveAs = 0;
                    if (saveAs >= 0 && !A.game.set().empty()) {
                        // riêng game: ghi nhớ bộ riêng (lần "lưu cho tất cả" sau này không đụng tới); tất cả: bộ chung, game này bỏ bộ riêng để dùng bộ vừa lưu
                        if (saveAs == 1) A.cfg.set(padOwnKey(portrait()), g_pad.save());
                        else { A.cfg.set(padLayoutKeyFor(portrait()), g_pad.save()); A.cfg.kv.erase(padOwnKey(portrait())); }
                        A.cfg.save();
                        g_pad.setEditing(false);
                        if (pausedEdit && !A.game.netActive()) Engine::get().setPaused(false);
                        pausedEdit = false;
                        toast(saveAs == 1 ? "Đã lưu vị trí phím ảo cho riêng game này" : "Đã lưu vị trí phím ảo cho tất cả game");
                    }
                }
                ImGui::End();
                ImGui::PopStyleVar(2);
                ImGui::PopStyleColor(2);
            }
        }
#endif
        bool showBar = !(g_fullscreen && A.screen == App::PLAYING);
        g_menuH = 0;
        if (showBar) uiMenuBar();
        if (A.screen != App::PLAYING) {
#ifdef FBA_IOS
            float mt = g_topInset + g_menuH;
#else
            float mt = g_menuH;
#endif
            ImGui::SetNextWindowPos(ImVec2(0, mt));
            ImGui::SetNextWindowSize(ImVec2((float)W, (float)H - mt));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
            ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::PopStyleVar(3);
            if (A.screen == App::LIBRARY) uiLibrary();
            else if (A.screen == App::ONLINE) uiOnline();
            else uiSettings();
            ImGui::End();
            uiGameInfo();
            uiDriverPicker();
        } else uiGameOverlay(W, H, g_menuH);
        uiDialogs();
        uiSlots();
        uiPmWindow();
        uiProfile();
        uiAdmin();
        uiInvites();
        uiCreateRoomDialog();
        uiSystemDialogs();
        if (A.fetch.running()) {
            ImGui::SetNextWindowPos(ImVec2(W / 2.f, H / 2.f), 0, ImVec2(.5f, .5f));
#ifdef FBA_IOS
            fitWindowSize(ImVec2(std::min(460.f, W - 20.f), 0));
#else
            fitWindowSize(ImVec2(460, 0));
#endif
            ImGui::Begin("fetch", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
            uint64_t d = A.fetch.done(), t = A.fetch.total();
            ui::cardTitle(ui::icon("ui/s_folder.png"), "Đang tải ROM từ Drive");
            ImGui::Text("%s.zip  (%d/%d)", A.fetch.current().c_str(), A.fetch.index() + 1, A.fetch.count());
            char ov[64];
            snprintf(ov, sizeof ov, "%.1f / %s MB", d / 1048576.0, t ? std::to_string((int)(t / 1048576)).c_str() : "?");
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10);
            ImGui::ProgressBar(t ? (float)((double)d / t) : 0.f, ImVec2(-1, 26), ov);
            ImGui::PopStyleVar();
            if (ui::soft("Huỷ", ImVec2(120, 38))) { A.afterFetch = nullptr; A.fetch.requestCancel(); }
            ImGui::End();
        }
        // thông báo lỗi
        if (!A.modalMsg.empty() && !ImGui::IsPopupOpen("Thông báo")) ImGui::OpenPopup("Thông báo");
#ifdef FBA_IOS
        fitWindowSize(ImVec2(std::min(500.f, W - 20.f), 0));
        ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(W - 20.f, H - 24.f));
#else
        fitWindowSize(ImVec2(500, 0));
#endif
        if (ImGui::BeginPopupModal("Thông báo", nullptr, ImGuiWindowFlags_NoResize)) {
            ImGui::PushTextWrapPos();
            ImGui::TextUnformatted(A.modalMsg.c_str());
            ImGui::PopTextWrapPos();
            ImGui::Dummy(ImVec2(0, 4));
            if (ui::orange("Đã hiểu", ImVec2(-1, 40))) { A.modalMsg.clear(); ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
        if (now() < A.toastUntil) {
            ImGui::SetNextWindowPos(ImVec2(W / 2.f, H - 36.f), 0, ImVec2(.5f, 1));
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::vcol(ui::TEXT, .92f));
            ImGui::PushStyleColor(ImGuiCol_Text, ui::vcol(ui::WHITE));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 22);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 10));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
            ImGui::Begin("toast", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav);
            ImGui::TextUnformatted(A.toast.c_str());
            ImGui::End();
            ImGui::PopStyleVar(3);
            ImGui::PopStyleColor(2);
        }
        ImGui::Render();
        SDL_RenderSetScale(ren, sc, sc);
        if (A.screen == App::PLAYING) SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); else SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
        SDL_RenderClear(ren);
        if (A.screen == App::PLAYING) { SDL_RenderSetScale(ren, 1, 1); drawGame(ren, (int)(W * sc), (int)(H * sc), (int)(g_menuH * sc)); SDL_RenderSetScale(ren, sc, sc); }
#ifdef FBA_IOS
        if (A.screen == App::PLAYING && !A.menuOpen) {
            SDL_RenderSetScale(ren, 1, 1);
            int pw = (int)std::lround(W * sc), ph = (int)std::lround(H * sc);
            static int lastW = 0, lastH = 0, lastFire = -1;
            {   // phím gộp + macro => nút trên phím ảo
                static std::string lastExtra = "-";
                std::vector<uint32_t> cmb(A.combos.begin(), A.combos.end());
                std::vector<std::string> mac;
                std::string sig;
                if (!A.replayOn) {
                    for (auto v : cmb) sig += std::to_string(v) + ",";
                    for (auto& m : A.macros) { mac.push_back(m.name.empty() ? "M" + std::to_string(mac.size() + 1) : m.name); sig += "|" + mac.back(); }
                } else cmb.clear();
                if (sig != lastExtra) { lastExtra = sig; g_pad.setExtras(cmb, mac); g_padDirty = true; }
            }
            static float lastVB = -1;
            if (g_padDirty || pw != lastW || ph != lastH || A.game.fireCount() != lastFire || std::fabs(lastVB - g_videoBottomPx) > 1) {
                lastVB = g_videoBottomPx;
                g_pad.setPortraitTop(ph > pw ? g_videoBottomPx : 0);
                int fire = A.game.fireCount() > 0 ? A.game.fireCount() : 4;
                if (!g_pad.editing()) g_pad.load(padLayoutRead(ph > pw));   // vị trí đã chỉnh (theo số nút bắn / OpenBOR)
                if (A.game.consoleSys() == SYS_NES) {
                    g_pad.setFireImages({"BUTTON_B", "BUTTON_A", "BUTTON_TB", "BUTTON_TA"});
                    g_pad.setFireLabels({"B", "A", "TB", "TA"});
                } else if (A.game.consoleSys() == SYS_SNES) {
                    g_pad.setFireImages({"BUTTON_Y", "BUTTON_X", "BUTTON_L1", "BUTTON_B", "BUTTON_A", "BUTTON_R1"});
                    g_pad.setFireLabels({"Y", "X", "L", "B", "A", "R"});
                } else if (A.game.consoleSys() == SYS_PS1) {
                    g_pad.setFireImages({"BUTTON_TRIANGLE", "BUTTON_CIRCLE", "BUTTON_CROSS", "BUTTON_SQUARE",
                                         "BUTTON_L1", "BUTTON_R1", "BUTTON_L2", "BUTTON_R2"});
                    g_pad.setFireLabels({"/\\", "O", "X", "[]", "L1", "R1", "L2", "R2"});
                } else {
                    g_pad.setFireImages(A.game.pak() ? std::vector<std::string>{"BUTTON_OB_1", "BUTTON_OB_2", "BUTTON_OB_3", "BUTTON_OB_4"}
                                                     : std::vector<std::string>{});
                    g_pad.setFireLabels({});
                }
                g_pad.setCoinSelect(A.game.consoleSys() != SYS_ARCADE);
                g_pad.layout(pw, ph, fire, g_padSize);
                lastW = pw; lastH = ph; lastFire = A.game.fireCount(); g_padDirty = false;
            }
            g_pad.setOnline(A.game.netActive());
            g_pad.setShowFire(!A.replayOn && !(g_padHideWithController && !A.pads.empty()));
            g_pad.draw(ren, g_padAlpha, A.game.netActive(), A.turboOn, A.game.netActive() ? A.game.plOf(A.game.netSlot()) : 0);
            SDL_RenderSetScale(ren, sc, sc);
        }
#endif
        ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), ren);
#ifdef FBA_IOS_SIM
        {   // chụp màn hình để kiểm tra bố cục: FBA_SHOT=<file.bmp> FBA_SHOT_FRAMES=<số khung>
            static int fr = 0;
            const char* shot = getenv("FBA_SHOT");
            if (getenv("FBA_SIM_MENU") && fr == 300) A.menuOpen = true;
            if (getenv("FBA_SIM_DIP") && fr == 300) openPanel(P_DIP);
            if (getenv("FBA_SIM_SLOTS") && fr == 280) { makeDirs(stateDir()); if (Engine::get().saveState(slotFile(3))) slotSaveThumb(3); }
            if (getenv("FBA_SIM_SLOTS") && fr == 300) openSlots(false);
            if (getenv("FBA_SIM_EDIT")) {   // thử chỉnh phím: bật chế độ chỉnh, kéo nút A sang trái
                auto fe = [](Uint32 t, float x, float y) { SDL_Event e{}; e.type = t; e.tfinger.fingerId = 7; e.tfinger.x = x; e.tfinger.y = y; SDL_PushEvent(&e); };
                if (fr == 300) g_pad.setEditing(true);
                if (fr == 305) fe(SDL_FINGERDOWN, 0.78f, 0.81f);
                if (fr == 306) fe(SDL_FINGERMOTION, 0.6f, 0.6f);
                if (fr == 307) fe(SDL_FINGERUP, 0.6f, 0.6f);
            }
            if (shot && ++fr == (getenv("FBA_SHOT_FRAMES") ? atoi(getenv("FBA_SHOT_FRAMES")) : 30)) {
                int ow, oh; SDL_GetRendererOutputSize(ren, &ow, &oh);
                SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, ow, oh, 32, SDL_PIXELFORMAT_ARGB8888);
                SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
                SDL_SaveBMP(s, shot); SDL_FreeSurface(s);
                g_quit = true;
            }
        }
#endif
        SDL_RenderPresent(ren);
    }
    leaveGame();
    A.lobby.close();
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
