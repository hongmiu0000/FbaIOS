#include "touchpad.h"

#include <algorithm>
#include <cmath>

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
};

void TouchPad::loadSkin(SDL_Renderer* ren, const std::vector<std::string>& dirs) {
    for (auto& kv : tex_) if (kv.second.t) SDL_DestroyTexture(kv.second.t);
    tex_.clear();
    for (const char* n : kNames) {
        for (auto& d : dirs) {
            std::string b = readFile(joinPath(d, std::string(n) + ".png"));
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
    w_ = w; h_ = h; fire_ = std::max(1, std::min(6, fire));
    ctrls_.clear();
    float u = std::min(w, h) / 360.f * std::max(0.6f, std::min(1.6f, k));   // 1 "dp" Android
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
        default: {   // 5-6 nút: hàng trên A B C, hàng dưới D E F (kiểu đấm / đá)
            float top = bottom - gap;
            pos = {{right - gap * 2, top}, {right - gap, top}, {right, top}, {right - gap * 2, bottom}, {right - gap, bottom}, {right, bottom}};
        }
    }
    for (int i = 0; i < fire_; ++i) { Ctrl c{(Id)(FIRE_A + i)}; c.r = br; c.cx = pos[i].first; c.cy = pos[i].second; ctrls_.push_back(c); }
    // góc trái trên: BẮT ĐẦU, BỎ XU, MENU (nút dẹt rộng 3.2r, cao 1.6r)
    float sr = 17 * u, margin = 14 * u;
    Ctrl s{START}; s.r = sr; s.cx = side + margin + sr * 1.6f; s.cy = margin + sr * 0.8f;
    Ctrl c{COIN}; c.r = sr; c.cx = s.cx; c.cy = s.cy + sr * 1.6f + 10 * u;
    Ctrl m{MENU}; m.r = sr; m.cx = s.cx; m.cy = c.cy + sr * 1.6f + 10 * u;
    ctrls_.push_back(s); ctrls_.push_back(c); ctrls_.push_back(m);
    // góc phải trên: PL (đổi vị trí online) + AUTO
    Ctrl p{PLAYER}; p.r = sr; p.cx = w - side - margin - sr * 1.6f; p.cy = margin + sr * 0.8f;
    Ctrl t{TURBO}; t.r = sr; t.cx = p.cx - sr * 3.2f - 12 * u; t.cy = p.cy;
    ctrls_.push_back(p); ctrls_.push_back(t);
    releaseAll();
}

bool TouchPad::inside(const Ctrl& c, float x, float y, float slack) const {
    if (c.id == STICK) return std::hypot(x - c.cx, y - c.cy) <= c.r * 1.5f * slack;
    if (c.id >= FIRE_A && c.id <= FIRE_F) {
        if (!showFire_) return false;
        return std::hypot(x - c.cx, y - c.cy) <= c.r * 1.12f * slack;
    }
    if ((c.id == COIN || c.id == START) && !showFire_) return false;
    if (c.id == PLAYER && !online_) return false;
    // nút dẹt
    return std::fabs(x - c.cx) <= c.r * 1.7f * slack && std::fabs(y - c.cy) <= c.r * 0.95f * slack;
}

bool TouchPad::hit(float x, float y) const {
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
        bool once = c.id == MENU || c.id == PLAYER || c.id == TURBO;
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
        for (Id id : fingers_[f]) if ((id == MENU || id == PLAYER || id == TURBO) && std::find(on.begin(), on.end(), id) == on.end()) on.push_back(id);
    }
    fingers_[f] = on;
    recalcDown();
    return true;
}

uint32_t TouchPad::mask() const {
    uint32_t m = stickBits_;
    for (auto& c : ctrls_) {
        if (!c.down) continue;
        if (c.id >= FIRE_A && c.id <= FIRE_F) m |= 1u << (B_A + (c.id - FIRE_A));
        else if (c.id == COIN) m |= 1u << B_COIN;
        else if (c.id == START) m |= 1u << B_START;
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

static void drawFit(SDL_Renderer* ren, SDL_Texture* t, int tw, int th, float x0, float y0, float x1, float y1) {
    float bw = x1 - x0, bh = y1 - y0;
    float s = std::min(bw / tw, bh / th);
    SDL_FRect r{x0 + (bw - tw * s) / 2, y0 + (bh - th * s) / 2, tw * s, th * s};
    SDL_RenderCopyF(ren, t, nullptr, &r);
}

void TouchPad::draw(SDL_Renderer* ren, float alpha, bool online, bool turboOn, int player) const {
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
                if (!showFire_) break;
                put(img("ANALOG"), nullptr, false, c.cx - c.r, c.cy - c.r, c.cx + c.r, c.cy + c.r);
                float kr = c.r * 0.42f, kx = stickHeld_ ? knobX_ : c.cx, ky = stickHeld_ ? knobY_ : c.cy;
                put(img("ANALOG_2"), nullptr, false, kx - kr, ky - kr, kx + kr, ky + kr);
                break;
            }
            case FIRE_A: case FIRE_B: case FIRE_C: case FIRE_D: case FIRE_E: case FIRE_F: {
                if (!showFire_) break;
                std::string n = std::string("BUTTON_") + (char)('A' + (c.id - FIRE_A));
                put(img(n), img(n + "_P"), c.down, c.cx - c.r, c.cy - c.r, c.cx + c.r, c.cy + c.r);
                break;
            }
            case COIN: case START: case MENU: case TURBO: case PLAYER: {
                if ((c.id == COIN || c.id == START) && !showFire_) break;
                if (c.id == PLAYER && !online) break;
                std::string n = c.id == COIN ? "BUTTON_COIN" : c.id == START ? "BUTTON_START" : c.id == MENU ? "BUTTON_MENU" : c.id == TURBO ? "BUTTON_TURBO" : "BUTTON_PLAYER";
                if (c.id == PLAYER && player >= 1 && player <= 3) n += std::to_string(player + 1);
                if (c.id == TURBO) { put(img(turboOn ? "BUTTON_TURBO_P" : "BUTTON_TURBO"), nullptr, c.down, c.cx - c.r * 1.6f, c.cy - c.r * 0.8f, c.cx + c.r * 1.6f, c.cy + c.r * 0.8f); break; }
                put(img(n), img(n + "_P"), c.down, c.cx - c.r * 1.6f, c.cy - c.r * 0.8f, c.cx + c.r * 1.6f, c.cy + c.r * 0.8f);
                break;
            }
            default: break;
        }
    }
}

}  // namespace fba
