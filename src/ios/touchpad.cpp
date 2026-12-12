#include "touchpad.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "../app/game.h"
#include "../app/util.h"
#include "../ui/theme.h"

namespace fba {

static const char* kNames[] = {
    "ANALOG", "ANALOG_2",
    "BUTTON_A", "BUTTON_B", "BUTTON_C", "BUTTON_D", "BUTTON_E", "BUTTON_F",
    "BUTTON_A_P", "BUTTON_B_P", "BUTTON_C_P", "BUTTON_D_P", "BUTTON_E_P", "BUTTON_F_P",
    "BUTTON_COIN", "BUTTON_COIN_P", "BUTTON_START", "BUTTON_START_P", "BUTTON_MENU", "BUTTON_MENU_P",
    "BUTTON_PLAYER", "BUTTON_PLAYER2", "BUTTON_PLAYER3", "BUTTON_PLAYER4", "BUTTON_TURBO", "BUTTON_TURBO_P",
    "BUTTON_SPEED", "BUTTON_SPEED_P",   // nút tăng tốc (skin có thể thiếu => dùng nền BUTTON_MENU + chữ "x2")
    "BUTTON_OB_1", "BUTTON_OB_2", "BUTTON_OB_3", "BUTTON_OB_4",   // OpenBOR: Đánh / Nhảy / Chiêu / Đòn 2
    "BUTTON_OB_1_P", "BUTTON_OB_2_P", "BUTTON_OB_3_P", "BUTTON_OB_4_P",
    "BUTTON_BLANK", "BUTTON_BLANK_P", "BUTTON_MACRO", "BUTTON_MACRO_P",   // phím gộp không có ảnh riêng / macro
    // NES / SNES (giống PadView Android: nhãn => BUTTON_<nhãn>, L / R => L1 / R1, Select thay Xu)
    "BUTTON_X", "BUTTON_X_P", "BUTTON_Y", "BUTTON_Y_P", "BUTTON_L1", "BUTTON_L1_P", "BUTTON_R1", "BUTTON_R1_P",
    "BUTTON_TA", "BUTTON_TA_P", "BUTTON_TB", "BUTTON_TB_P", "BUTTON_SELECT", "BUTTON_SELECT_P",
    // PS1: △ ○ ✕ □ + L2 / R2 (L1 / R1 ở trên)
    "BUTTON_TRIANGLE", "BUTTON_TRIANGLE_P", "BUTTON_CIRCLE", "BUTTON_CIRCLE_P", "BUTTON_CROSS", "BUTTON_CROSS_P",
    "BUTTON_SQUARE", "BUTTON_SQUARE_P", "BUTTON_L2", "BUTTON_L2_P", "BUTTON_R2", "BUTTON_R2_P",
};

void TouchPad::loadSkin(SDL_Renderer* ren, const std::vector<std::string>& dirs) {
    for (auto& kv : tex_) if (kv.second.t) SDL_DestroyTexture(kv.second.t);
    tex_.clear();
    std::vector<std::string> names(std::begin(kNames), std::end(kNames));
    // ảnh phím gộp button_ab, button_abc… (mọi tổ hợp >= 2 nút A–F; skin đi kèm nằm trong gói dữ liệu nên không liệt kê thư mục được)
    for (int m = 1; m < 64; ++m) {
        std::string k;
        for (int f = 0; f < 6; ++f) if (m & (1 << f)) k += (char)('a' + f);
        if (k.size() < 2) continue;
        names.push_back("button_" + k);
        names.push_back("button_" + k + "_P");
    }
    for (const std::string& n : names) {
        for (auto& d : dirs) {
            std::string b = readFile(joinPath(d, n + ".png"));
            if (b.empty()) continue;
            int w = 0, h = 0;
            unsigned char* px = ui::decodeImage(b, &w, &h);
            if (!px) continue;
            SDL_Texture* t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
            if (t) {
                SDL_UpdateTexture(t, nullptr, px, w * 4);
                SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
                tex_[n] = {t, w, h};
            }
            ui::freeImage(px);
            break;
        }
    }
}

const TouchPad::Tex* TouchPad::img(const std::string& name) const {
    auto it = tex_.find(name);
    return it == tex_.end() ? nullptr : &it->second;
}

void TouchPad::layout(int w, int h, int fire, float k) {
    w_ = w; h_ = h; fire_ = std::max(1, std::min(8, fire));
    ctrls_.clear();
    const bool port = portTop_ > 0 && portTop_ < h * 0.8f;   // màn hình dọc: phím nhỏ hơn để cần gạt và cụm nút không chồng nhau
    float u = std::min(w, h) / (port ? 460.f : 360.f) * std::max(0.6f, std::min(1.6f, k));   // 1 "dp" Android
    float side = w * 0.045f;                                                // chừa tai thỏ / góc bo màn hình
    float stickR = 70 * u;
    Ctrl st{STICK}; st.r = stickR; st.cx = side + 28 * u + stickR; st.cy = h - stickR - 40 * u;
    ctrls_.push_back(st);
    float br = 33 * u, gap = br * 2.35f;
    float right = w - side - br - 26 * u, bottom = h - br - 36 * u;
    std::vector<std::pair<float, float>> pos;
    switch (fire_) {
        case 1: pos = {{right, bottom}}; break;
        case 2: pos = {{right - gap, bottom}, {right, bottom - gap * 0.45f}}; break;
        case 3: pos = {{right - gap * 2, bottom}, {right - gap, bottom - gap * 0.35f}, {right, bottom - gap * 0.7f}}; break;
        case 4: pos = {{right - gap, bottom}, {right, bottom - gap * 0.5f}, {right - gap * 1.5f, bottom - gap}, {right - gap * 0.5f, bottom - gap * 1.5f}}; break;
        case 7: case 8: {   // PS1: hình thoi △ ○ ✕ □ + hàng vai L2 L1 R1 R2 phía trên (nút vai nhỏ hơn)
            float d = gap * 0.66f, cx = right - d, cy = bottom - d, sr2 = br * 0.74f, s2 = sr2 * 2.3f;
            float sy = cy - d - br - sr2 - 8 * u;
            pos = {{cx, cy - d}, {cx + d, cy}, {cx, cy + d}, {cx - d, cy},
                   {cx - s2 * 0.5f, sy}, {cx + s2 * 0.5f, sy}, {cx - s2 * 1.5f, sy}, {cx + s2 * 1.5f, sy}};
            break;
        }
        default: {   // 5-6 nút: hàng trên A B C, hàng dưới D E F (kiểu đấm / đá)
            float top = bottom - gap;
            pos = {{right - gap * 2, top}, {right - gap, top}, {right, top}, {right - gap * 2, bottom}, {right - gap, bottom}, {right, bottom}};
        }
    }
    for (int i = 0; i < fire_; ++i) {
        Ctrl c{fireId(i)};
        c.r = fire_ >= 7 && i >= 4 ? br * 0.74f : br;   // PS1: nút vai nhỏ
        c.cx = pos[i].first; c.cy = pos[i].second; ctrls_.push_back(c);
    }
    // góc trái trên: BẮT ĐẦU, BỎ XU, MENU (nút dẹt rộng 3.2r, cao 1.6r)
    float sr = 17 * u, margin = 14 * u;
    Ctrl s{START}; s.r = sr; s.cx = side + margin + sr * 1.6f; s.cy = margin + sr * 0.8f;
    Ctrl c{COIN}; c.r = sr; c.cx = s.cx; c.cy = s.cy + sr * 1.6f + 10 * u;
    Ctrl m{MENU}; m.r = sr; m.cx = s.cx; m.cy = c.cy + sr * 1.6f + 10 * u;
    ctrls_.push_back(s); ctrls_.push_back(c); ctrls_.push_back(m);
    // góc phải trên: PL (đổi vị trí online) + AUTO
    Ctrl p{PLAYER}; p.r = sr; p.cx = w - side - margin - sr * 1.6f; p.cy = margin + sr * 0.8f;
    Ctrl t{TURBO}; t.r = sr; t.cx = p.cx - sr * 3.2f - 12 * u; t.cy = p.cy;
    Ctrl sp{SPEED}; sp.r = sr; sp.cx = t.cx - sr * 3.2f - 12 * u; sp.cy = t.cy;   // nút tăng tốc: bên trái nút AUTO (kéo được)
    if (port) {   // dọc (giống Android): một hàng ngay dưới hình game
        float y = portTop_ + margin + sr * 0.8f;
        for (Ctrl* q : {&s, &c, &m}) q->cy = y;
        c.cx = s.cx + sr * 3.2f + 6 * u;
        m.cx = c.cx + sr * 3.2f + 6 * u;
        ctrls_[ctrls_.size() - 3] = s; ctrls_[ctrls_.size() - 2] = c; ctrls_[ctrls_.size() - 1] = m;
        p.cy = t.cy = sp.cy = y;
    }
    ctrls_.push_back(p); ctrls_.push_back(t); ctrls_.push_back(sp);
    // phím gộp: hàng 4 nút phía trên cụm nút bắn, ô 5 xếp hàng thứ 2 (như PadView Android)
    {
        float cr = 27 * u;
        int k = 0;
        for (int i = 0; i < COMBOS && i < (int)combos_.size(); ++i) {
            if (!combos_[i]) continue;
            Ctrl cb{(Id)(COMBO_0 + i)}; cb.r = cr;
            cb.cx = right - (k % 4) * cr * 2.4f;
            cb.cy = std::max(cr + 60 * u, (fire_ >= 5 ? bottom - gap * 2.1f : bottom - gap * 2.4f) - (k / 4) * cr * 2.4f);
            if (port) {          // dọc: hàng ngay dưới hàng BẮT ĐẦU / MENU, canh phải
                cb.cx = right + br - cr - (k % 5) * cr * 2.4f;
                cb.cy = m.cy + sr * 0.8f + 14 * u + cr + (k / 5) * cr * 2.4f;
            } else if (fire_ >= 7) {   // PS1: phía trên đã có hàng nút vai => xếp bên trái hình thoi
                cb.cx = right - gap * 0.66f * 2 - br - cr - 14 * u - (k % 4) * cr * 2.4f;
                cb.cy = bottom - (k / 4) * cr * 2.4f;
            }
            ctrls_.push_back(cb); ++k;
        }
    }
    // macro: một hàng phía trên cần gạt
    {
        float mr = 26 * u;
        // dọc: hàng dưới hàng MENU, canh trái; đụng phím gộp thì xuống hàng kế
        float comboLeft = 1e9f, comboY = 0;
        for (auto& q : ctrls_) if (q.id >= COMBO_0 && q.id < COMBO_0 + COMBOS) { comboLeft = std::min(comboLeft, q.cx - q.r); comboY = std::max(comboY, q.cy); }
        int n = std::min(MACROS, (int)macros_.size());
        float rowY = m.cy + sr * 0.8f + 14 * u + mr;
        if (port && n && st.cx - stickR + mr + (n - 1) * mr * 2.3f + mr > comboLeft - 8 * u) rowY = comboY + 27 * u + 10 * u + mr;
        for (int i = 0; i < n; ++i) {
            Ctrl mc{(Id)(MACRO_0 + i)}; mc.r = mr;
            mc.cx = st.cx - stickR + mr + i * mr * 2.3f;
            mc.cy = port ? rowY : std::max(m.cy + sr * 0.8f + 8 * u + mr, st.cy - stickR * 1.45f - mr);   // không đè nút MENU
            ctrls_.push_back(mc);
        }
    }
    for (auto& c : ctrls_) c.baseR = c.r;
    defaults_ = ctrls_;
    applyOverrides();
    releaseAll();
}

TouchPad::Ctrl* TouchPad::find(int id) {
    for (auto& c : ctrls_) if (c.id == id) return &c;
    return nullptr;
}

void TouchPad::applyOverrides() {
    for (auto& c : ctrls_) {
        auto it = ov_.find(c.id);
        if (it == ov_.end()) continue;
        c.cx = it->second.nx * w_; c.cy = it->second.ny * h_;
        c.r = c.baseR * it->second.s;
    }
}

std::string TouchPad::save() const {
    std::string s;
    char b[96];
    for (auto& kv : ov_) { snprintf(b, sizeof b, "%d:%.4f,%.4f,%.3f;", kv.first, kv.second.nx, kv.second.ny, kv.second.s); s += b; }
    return s;
}

void TouchPad::load(const std::string& s) {
    ov_.clear();
    size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find(';', p);
        if (e == std::string::npos) e = s.size();
        int id; Saved v;
        if (sscanf(s.substr(p, e - p).c_str(), "%d:%f,%f,%f", &id, &v.nx, &v.ny, &v.s) == 4 && id >= 0 && id < COUNT)
            ov_[id] = {std::max(0.f, std::min(1.f, v.nx)), std::max(0.f, std::min(1.f, v.ny)), std::max(0.4f, std::min(2.5f, v.s))};
        p = e + 1;
    }
    applyOverrides();
}

static const char* kCtrlNames[] = {"Cần gạt", "Nút A", "Nút B", "Nút C", "Nút D", "Nút E", "Nút F", "Bỏ xu", "Bắt đầu", "Menu", "Đổi PL", "Auto",
                                   "Gộp 1", "Gộp 2", "Gộp 3", "Gộp 4", "Gộp 5", "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Macro 5", "Macro 6",
                                   "Nút G", "Nút H", "Tăng tốc"};
static_assert(sizeof(kCtrlNames) / sizeof(kCtrlNames[0]) == TouchPad::COUNT, "tên nút");

std::string TouchPad::selectedName() const { return sel_ >= 0 && sel_ < COUNT ? kCtrlNames[sel_] : ""; }

float TouchPad::selectedScale() const {
    if (sel_ < 0) return 1.f;
    auto it = ov_.find(sel_);
    return it == ov_.end() ? 1.f : it->second.s;
}

void TouchPad::setSelectedScale(float s) {
    Ctrl* c = find(sel_);
    if (!c) return;
    Saved& v = ov_[sel_];
    if (v.nx == 0 && v.ny == 0) { v.nx = c->cx / w_; v.ny = c->cy / h_; }
    v.s = std::max(0.4f, std::min(2.5f, s));
    applyOverrides();
}

void TouchPad::pushUndo() {
    undo_.push_back(ov_);
    if (undo_.size() > 40) undo_.erase(undo_.begin());
}

bool TouchPad::undo() {
    if (undo_.empty()) return false;
    ov_ = undo_.back(); undo_.pop_back();
    ctrls_ = defaults_;
    applyOverrides();
    return true;
}

void TouchPad::resetLayout() {
    pushUndo();
    ov_.clear();
    ctrls_ = defaults_;
    sel_ = -1;
}

bool TouchPad::editHandle(const SDL_Event& e) {
    float x = e.tfinger.x * w_, y = e.tfinger.y * h_;
    SDL_FingerID f = e.tfinger.fingerId;
    if (e.type == SDL_FINGERDOWN) {
        // nút trên cùng trúng ngón tay (duyệt ngược: nút vẽ sau nằm trên)
        for (int i = (int)ctrls_.size() - 1; i >= 0; --i) {
            const Ctrl& c = ctrls_[i];
            bool pill = isPill(c.id);
            bool in = pill ? (std::fabs(x - c.cx) <= c.r * 1.8f && std::fabs(y - c.cy) <= c.r * 1.0f) : std::hypot(x - c.cx, y - c.cy) <= c.r * 1.15f;
            if (!in) continue;
            pushUndo();
            sel_ = c.id; dragF_ = f; dragDx_ = c.cx - x; dragDy_ = c.cy - y;
            return true;
        }
        sel_ = -1;
        return false;
    }
    if (f != dragF_) return false;
    if (e.type == SDL_FINGERUP) { dragF_ = -1; return true; }
    Ctrl* c = find(sel_);
    if (!c) return true;
    float nx = std::max(c->r * 0.5f, std::min(w_ - c->r * 0.5f, x + dragDx_));
    float ny = std::max(c->r * 0.5f, std::min(h_ - c->r * 0.5f, y + dragDy_));
    Saved& v = ov_[sel_];
    float s = ov_.count(sel_) && v.s > 0 ? v.s : 1.f;
    v = {nx / w_, ny / h_, s};
    applyOverrides();
    return true;
}

bool TouchPad::inside(const Ctrl& c, float x, float y, float slack) const {
    if (c.id == STICK) return std::hypot(x - c.cx, y - c.cy) <= c.r * 1.5f * slack;
    if (fireIndex(c.id) >= 0 || c.id >= COMBO_0) {
        if (!showFire_) return false;
        return std::hypot(x - c.cx, y - c.cy) <= c.r * 1.12f * slack;
    }
    if ((c.id == COIN || c.id == START) && !showFire_) return false;
    if (c.id == PLAYER && !online_) return false;
    // nút dẹt
    return std::fabs(x - c.cx) <= c.r * 1.7f * slack && std::fabs(y - c.cy) <= c.r * 0.95f * slack;
}

bool TouchPad::hit(float x, float y) const {
    if (editing_) {
        for (auto& c : ctrls_) {
            bool pill = isPill(c.id);
            if (pill ? (std::fabs(x - c.cx) <= c.r * 1.8f && std::fabs(y - c.cy) <= c.r * 1.0f) : std::hypot(x - c.cx, y - c.cy) <= c.r * 1.15f) return true;
        }
        return false;
    }
    for (auto& c : ctrls_) {
        if (c.id == STICK && !showFire_) continue;
        if (inside(c, x, y, 1.f)) return true;
    }
    return false;
}

void TouchPad::updateStick(float x, float y) {
    const Ctrl& c = ctrls_[0];
    float dx = x - c.cx, dy = y - c.cy, d = std::hypot(dx, dy);
    float lim = c.r * 0.6f;
    knobX_ = c.cx + (d > lim ? dx / d * lim : dx);
    knobY_ = c.cy + (d > lim ? dy / d * lim : dy);
    stickBits_ = 0;
    if (d < c.r * 0.22f) return;
    // 8 hướng: mỗi hướng 45°, góc chéo bật cả 2 bit
    float a = std::atan2(dy, dx) * 180.f / 3.14159265f;   // 0 = phải, 90 = xuống
    if (a < 0) a += 360;
    int sec = (int)std::floor((a + 22.5f) / 45.f) % 8;
    static const uint32_t dirs[8] = {
        1u << B_RIGHT, (1u << B_RIGHT) | (1u << B_DOWN), 1u << B_DOWN, (1u << B_DOWN) | (1u << B_LEFT),
        1u << B_LEFT, (1u << B_LEFT) | (1u << B_UP), 1u << B_UP, (1u << B_UP) | (1u << B_RIGHT)};
    stickBits_ = dirs[sec];
}

void TouchPad::recalcDown() {
    for (auto& c : ctrls_) if (c.id != STICK) c.down = false;
    for (auto& f : fingers_) for (Id id : f.second) for (auto& c : ctrls_) if (c.id == id) c.down = true;
}

bool TouchPad::handle(const SDL_Event& e) {
    if (ctrls_.empty()) return false;
    if (e.type != SDL_FINGERDOWN && e.type != SDL_FINGERMOTION && e.type != SDL_FINGERUP) return false;
    if (editing_) return editHandle(e);
    float x = e.tfinger.x * w_, y = e.tfinger.y * h_;
    SDL_FingerID f = e.tfinger.fingerId;
    if (e.type == SDL_FINGERUP) {
        bool had = fingers_.count(f) || (stickHeld_ && f == stickFinger_);
        fingers_.erase(f);
        if (stickHeld_ && f == stickFinger_) { stickHeld_ = false; stickBits_ = 0; stickFinger_ = -1; }
        recalcDown();
        return had;
    }
    if (stickHeld_ && f == stickFinger_) { updateStick(x, y); return true; }
    if (e.type == SDL_FINGERDOWN && showFire_ && inside(ctrls_[0], x, y, 1.f)) {
        stickHeld_ = true; stickFinger_ = f; updateStick(x, y);
        return true;
    }
    // nút: ngón tay trượt qua nút khác vẫn bấm được (như Android); nút một lần chỉ nhận lúc vừa chạm
    std::vector<Id> on;
    for (auto& c : ctrls_) {
        if (c.id == STICK) continue;
        bool once = c.id == MENU || c.id == PLAYER || c.id == TURBO || c.id == SPEED || isMacro(c.id);
        if (once && e.type != SDL_FINGERDOWN) continue;
        if (!inside(c, x, y, 1.f)) continue;
        if (once) taps_[c.id] = true;
        on.push_back(c.id);
    }
    bool known = fingers_.count(f) > 0;
    if (e.type == SDL_FINGERDOWN && on.empty()) return false;
    if (e.type == SDL_FINGERMOTION && !known) return false;
    // giữ nút một lần như đang bấm cho tới khi nhấc tay (để vẽ ảnh _P)
    if (e.type == SDL_FINGERMOTION) {
        for (Id id : fingers_[f]) if ((id == MENU || id == PLAYER || id == TURBO || id == SPEED || isMacro(id)) && std::find(on.begin(), on.end(), id) == on.end()) on.push_back(id);
    }
    fingers_[f] = on;
    recalcDown();
    return true;
}

uint32_t TouchPad::mask() const {
    uint32_t m = stickBits_;
    for (auto& c : ctrls_) {
        if (!c.down) continue;
        if (fireIndex(c.id) >= 0) m |= 1u << (B_A + fireIndex(c.id));
        else if (c.id == COIN) m |= 1u << B_COIN;
        else if (c.id == START) m |= 1u << B_START;
        else if (c.id >= COMBO_0 && c.id < COMBO_0 + COMBOS && c.id - COMBO_0 < (int)combos_.size()) m |= combos_[c.id - COMBO_0];
    }
    return m;
}

bool TouchPad::takeTap(Id id) {
    bool v = taps_[id];
    taps_[id] = false;
    return v;
}

void TouchPad::releaseAll() {
    fingers_.clear();
    stickHeld_ = false; stickFinger_ = -1; stickBits_ = 0;
    for (auto& c : ctrls_) c.down = false;
    for (bool& t : taps_) t = false;
}

/** Ảnh skin cho phím gộp chỉ gồm nút A–F (>= 2 nút): button_ab, button_abc… */
std::string TouchPad::comboImage(uint32_t m) const {
    std::string k;
    for (int f = 0; f < 6; ++f) if (m & (1u << (B_A + f))) k += (char)('a' + f);
    if (k.size() < 2 || (m & ~(0x3Fu << B_A))) return "";
    return "button_" + k;
}

std::string TouchPad::comboText(uint32_t m) const {
    std::string t;
    for (int f = 0; f < 6; ++f) if (m & (1u << (B_A + f))) t += (char)('A' + f);
    if (m & (1u << B_COIN)) t += t.empty() ? "Xu" : "+Xu";
    if (m & (1u << B_START)) t += t.empty() ? "St" : "+St";
    return t;
}

std::string TouchPad::fireImage(int fi, bool* blank) const {
    if (blank) *blank = false;
    if (fi < (int)fireImg_.size() && img(fireImg_[fi])) return fireImg_[fi];
    if (fi < (int)fireLbl_.size() && !fireLbl_[fi].empty() && img("BUTTON_BLANK")) {   // skin thiếu ảnh riêng => nút trống + chữ
        if (blank) *blank = true;
        return "BUTTON_BLANK";
    }
    return fi < 6 ? std::string("BUTTON_") + (char)('A' + fi) : std::string("BUTTON_BLANK");
}

std::vector<TouchPad::Label> TouchPad::labels() const {
    std::vector<Label> out;
    if (!showFire_ && !editing_) return out;
    for (auto& c : ctrls_) {
        if (fireIndex(c.id) >= 0) {
            bool blank = false;
            fireImage(fireIndex(c.id), &blank);
            if (blank) out.push_back({c.cx, c.cy, c.r, fireLbl_[fireIndex(c.id)], c.down});
        } else if (c.id >= COMBO_0 && c.id < COMBO_0 + COMBOS) {
            int i = c.id - COMBO_0;
            if (i >= (int)combos_.size()) continue;
            std::string n = comboImage(combos_[i]);
            if (!n.empty() && img(n)) continue;   // skin có ảnh riêng, không ghi chữ
            out.push_back({c.cx, c.cy, c.r, comboText(combos_[i]), c.down});
        } else if (c.id >= MACRO_0 && c.id < MACRO_0 + MACROS) {
            int i = c.id - MACRO_0;
            if (i < (int)macros_.size()) out.push_back({c.cx, c.cy, c.r, macros_[i], c.down});
        } else if (c.id == SPEED) {
            out.push_back({c.cx, c.cy, c.r, "x" + std::to_string(speed_), c.down});
        }
    }
    return out;
}

static void drawFit(SDL_Renderer* ren, SDL_Texture* t, int tw, int th, float x0, float y0, float x1, float y1) {
    float bw = x1 - x0, bh = y1 - y0;
    float s = std::min(bw / tw, bh / th);
    SDL_FRect r{x0 + (bw - tw * s) / 2, y0 + (bh - th * s) / 2, tw * s, th * s};
    SDL_RenderCopyF(ren, t, nullptr, &r);
}

void TouchPad::draw(SDL_Renderer* ren, float alpha, bool online, bool turboOn, int player) const {
    if (editing_) { online = true; }
    const bool showFire = showFire_ || editing_;
    Uint8 a = (Uint8)std::max(0.f, std::min(255.f, alpha * 255));
    auto put = [&](const Tex* t, const Tex* pressed, bool down, float x0, float y0, float x1, float y1) {
        if (!t) return;
        const Tex* use = down && pressed ? pressed : t;
        SDL_SetTextureAlphaMod(use->t, down ? (Uint8)std::min(255, a + 60) : a);
        SDL_SetTextureColorMod(use->t, down && !pressed ? 170 : 255, down && !pressed ? 170 : 255, down && !pressed ? 170 : 255);
        drawFit(ren, use->t, use->w, use->h, x0, y0, x1, y1);
    };
    for (auto& c : ctrls_) {
        switch (c.id) {
            case STICK: {
                if (!showFire) break;
                put(img("ANALOG"), nullptr, false, c.cx - c.r, c.cy - c.r, c.cx + c.r, c.cy + c.r);
                float kr = c.r * 0.42f, kx = stickHeld_ ? knobX_ : c.cx, ky = stickHeld_ ? knobY_ : c.cy;
                put(img("ANALOG_2"), nullptr, false, kx - kr, ky - kr, kx + kr, ky + kr);
                break;
            }
            case FIRE_A: case FIRE_B: case FIRE_C: case FIRE_D: case FIRE_E: case FIRE_F: case FIRE_G: case FIRE_H: {
                if (!showFire) break;
                int fi = fireIndex(c.id);
                std::string n = fireImage(fi, nullptr);
                put(img(n), img(n + "_P"), c.down, c.cx - c.r, c.cy - c.r, c.cx + c.r, c.cy + c.r);
                break;
            }
            case COIN: case START: case MENU: case TURBO: case PLAYER: case SPEED: {
                if ((c.id == COIN || c.id == START) && !showFire) break;
                if (c.id == PLAYER && !online) break;
                if (c.id == SPEED) {   // nút tăng tốc: nền BUTTON_SPEED (nếu skin có) hoặc BUTTON_MENU; chữ "x2" vẽ bằng ImGui qua labels()
                    const std::string bg = img("BUTTON_SPEED") ? "BUTTON_SPEED" : "BUTTON_MENU";
                    put(img(bg), img(bg + "_P"), c.down, c.cx - c.r * 1.6f, c.cy - c.r * 0.8f, c.cx + c.r * 1.6f, c.cy + c.r * 0.8f);
                    break;
                }
                std::string n = c.id == COIN ? (coinSelect_ && img("BUTTON_SELECT") ? "BUTTON_SELECT" : "BUTTON_COIN") : c.id == START ? "BUTTON_START" : c.id == MENU ? "BUTTON_MENU" : c.id == TURBO ? "BUTTON_TURBO" : "BUTTON_PLAYER";
                if (c.id == PLAYER && player >= 1 && player <= 3) n += std::to_string(player + 1);
                if (c.id == TURBO) { put(img(turboOn ? "BUTTON_TURBO_P" : "BUTTON_TURBO"), nullptr, c.down, c.cx - c.r * 1.6f, c.cy - c.r * 0.8f, c.cx + c.r * 1.6f, c.cy + c.r * 0.8f); break; }
                put(img(n), img(n + "_P"), c.down, c.cx - c.r * 1.6f, c.cy - c.r * 0.8f, c.cx + c.r * 1.6f, c.cy + c.r * 0.8f);
                break;
            }
            default: {
                if (!showFire) break;
                std::string n;
                if (c.id >= COMBO_0 && c.id < COMBO_0 + COMBOS) {
                    int i = c.id - COMBO_0;
                    n = i < (int)combos_.size() ? comboImage(combos_[i]) : "";
                    if (n.empty() || !img(n)) n = "BUTTON_BLANK";
                } else n = img("BUTTON_MACRO") ? "BUTTON_MACRO" : "BUTTON_BLANK";
                put(img(n), img(n + "_P"), c.down, c.cx - c.r, c.cy - c.r, c.cx + c.r, c.cy + c.r);
                break;
            }
        }
        if (editing_) {   // khung quanh từng nút; nút đang chọn màu cam đậm
            bool pill = isPill(c.id);
            float hw = pill ? c.r * 1.75f : c.r * 1.08f, hh = pill ? c.r * 0.95f : c.r * 1.08f;
            bool selc = c.id == sel_;
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(ren, selc ? 255 : 255, selc ? 150 : 255, selc ? 60 : 255, selc ? 255 : 110);
            for (int k = 0; k < (selc ? 3 : 1); ++k) {
                SDL_FRect r{c.cx - hw - k, c.cy - hh - k, (hw + k) * 2, (hh + k) * 2};
                SDL_RenderDrawRectF(ren, &r);
            }
        }
    }
}

}  // namespace fba
