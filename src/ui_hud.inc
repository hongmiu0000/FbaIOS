// ======================= HUD trợ lý game IGW / IGS =======================
// Vẽ đè lên khung hình game: thanh máu kẻ địch, số sát thương bay lên, vật phẩm đang chọn của P1..P4.
// Port từ IgsHudView.kt bên Android (cùng bố cục buffer do Engine::readIgsHud trả về).
//
// Bố cục buffer (128 số nguyên):
//   [0] số thứ tự khung  ·  [1] số kẻ địch  ·  [2] hồ sơ game
//   [4+p] id vật phẩm P(p+1)      ·  [8+p] số lượng
//   [16+i*6 + 0..5] = máu, máu tối đa, x, y, sát thương, uid  (i = kẻ địch thứ i)

static constexpr int HUD_POP_MS = 520;        // số sát thương sống bao lâu
static constexpr int HUD_POPS = 24;           // số ô hiệu ứng dùng xoay vòng

struct HudPop {
    float x = 0, y = 0;
    std::string text;
    uint32_t color = 0;
    double startAt = 0;
    bool alive = false;
};

static int32_t g_hudBuf[Engine::kHudSize] = {};
static bool g_hudHas = false;
static int g_hudLastSeq = -1;
static HudPop g_hudPops[HUD_POPS];
static int g_hudPopCursor = 0;

/** Chữ có viền đen cho dễ đọc trên nền game. cx < 0 = canh trái, ngược lại canh giữa tại cx. */
static void hudText(ImDrawList* dl, ImFont* font, float size, float cx, float y, uint32_t fill, uint32_t outline,
                    const char* s, bool center = true) {
    ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0, s);
    float x = center ? cx - ts.x * .5f : cx;
    const float o = std::max(1.2f, size * 0.10f);
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
            if (dx || dy) dl->AddText(font, size, ImVec2(x + dx * o, y + dy * o), outline, s);
    dl->AddText(font, size, ImVec2(x, y), fill, s);
}

static void hudClear() {
    memset(g_hudBuf, 0, sizeof g_hudBuf);
    g_hudHas = false;
    g_hudLastSeq = -1;
    for (auto& p : g_hudPops) p.alive = false;
}

static void hudSpawnPop(float x, float y, int dmgValue, double now) {
    HudPop& s = g_hudPops[g_hudPopCursor];
    g_hudPopCursor = (g_hudPopCursor + 1) % HUD_POPS;
    s.x = x + ((g_hudPopCursor % 5) - 2) * 5.f;
    s.y = y;
    s.text = "-" + std::to_string(dmgValue);
    s.color = dmgValue >= 3000 ? IM_COL32(255, 86, 64, 255)
              : dmgValue >= 1200 ? IM_COL32(255, 178, 56, 255)
                                 : IM_COL32(255, 232, 74, 255);
    s.startAt = now;
    s.alive = true;
}

/** Đọc số liệu HUD từ lõi (mỗi khung) và tạo hiệu ứng sát thương. */
static void hudPoll() {
    if (A.screen != App::PLAYING || !A.game.loaded()) { if (g_hudHas) hudClear(); return; }
    if (!A.hudHp && !A.hudDmg && !A.hudItem) { if (g_hudHas) hudClear(); return; }
    int32_t buf[Engine::kHudSize] = {};
    if (!Engine::get().readIgsHud(buf, Engine::kHudSize)) { g_hudHas = false; return; }
    memcpy(g_hudBuf, buf, sizeof g_hudBuf);
    g_hudHas = true;
    const int seq = g_hudBuf[0];
    if (seq == g_hudLastSeq) return;
    g_hudLastSeq = seq;
    if (!A.hudDmg) return;

    const float gx = g_gameRect.x, gy = g_gameRect.y, gw = g_gameRect.w, gh = g_gameRect.h;
    if (gw <= 10.f || gh <= 10.f) return;
    FrameInfo fi = Engine::get().frameInfo();
    const float fw = fi.w > 0 ? (float)fi.w : 448.f, fh = fi.h > 0 ? (float)fi.h : 224.f;
    const float sx = gw / fw, sy = gh / fh;
    const double tnow = now();
    const int count = std::max(0, std::min(16, g_hudBuf[1]));
    for (int i = 0; i < count; ++i) {
        const int base = 16 + i * 6;
        const int dmg = g_hudBuf[base + 4];
        if (dmg <= 0) continue;
        const float px = gx + g_hudBuf[base + 2] * sx;
        const float py = gy + (g_hudBuf[base + 3] - 74) * sy - 14.f;
        if (px < gx - 48.f * sx || px > gx + gw + 48.f * sx || py < gy - 64.f * sy || py > gy + gh + 48.f * sy) continue;
        hudSpawnPop(std::min(std::max(px, gx + 16.f), gx + gw - 16.f),
                    std::min(std::max(py, gy + 14.f), gy + gh - 14.f), dmg * 100, tnow);
    }
}

static void hudDrawEnemyBars(ImDrawList* dl, ImFont* font, float gx, float gy, float gw, float gh, float sx, float sy) {
    const int count = std::max(0, std::min(16, g_hudBuf[1]));
    if (!count) return;
    const float barW = std::min(std::max(44.f * sx, 40.f), 80.f);
    const float barH = 6.5f, corner = barH * .45f;
    const float ts = std::min(std::max(17.f * sy, 17.f), 30.f);   // số máu to hơn (màn PC lớn)
    for (int i = 0; i < count; ++i) {
        const int base = 16 + i * 6;
        const int hp = g_hudBuf[base], maxHp = g_hudBuf[base + 1];
        if (hp <= 0) continue;
        const float rawX = gx + g_hudBuf[base + 2] * sx, rawY = gy + (g_hudBuf[base + 3] - 74) * sy;
        if (rawX < gx - 48.f * sx || rawX > gx + gw + 48.f * sx || rawY < gy - 64.f * sy || rawY > gy + gh + 48.f * sy) continue;
        const float cx = std::min(std::max(rawX, gx + barW * .5f + 2.f), gx + gw - barW * .5f - 2.f);
        const float top = std::min(std::max(rawY, gy + ts + 4.f), gy + gh - barH - 4.f);
        const float ratio = maxHp > 0 ? std::min(std::max((float)hp / (float)maxHp, 0.f), 1.f) : 1.f;
        const float l = cx - barW * .5f, r = cx + barW * .5f, b = top + barH;
        dl->AddRectFilled(ImVec2(l - 1, top - 1), ImVec2(r + 1, b + 1), IM_COL32(10, 12, 18, 195), corner);
        if (ratio > .01f) {
            uint32_t c = ratio > .667f ? IM_COL32(60, 232, 106, 255)
                         : ratio > .333f ? IM_COL32(255, 168, 42, 255)
                                         : IM_COL32(255, 58, 78, 255);
            dl->AddRectFilled(ImVec2(l, top), ImVec2(l + barW * ratio, b), c, corner);
        }
        dl->AddRect(ImVec2(l, top), ImVec2(r, b), IM_COL32(255, 255, 255, 210), corner, 0, 1.f);
        std::string label = std::to_string((long long)hp * 100);
        hudText(dl, font, ts, cx, top - ts - 2.5f, IM_COL32_WHITE, IM_COL32(0, 0, 0, 235), label.c_str());
    }
}

static void hudDrawPops(ImDrawList* dl, ImFont* font, double now) {
    const float baseSize = 22.f;   // số sát thương to hơn (màn PC lớn)
    for (auto& p : g_hudPops) {
        if (!p.alive) continue;
        const double el = (now - p.startAt) * 1000.0;
        if (el < 0 || el >= HUD_POP_MS) { p.alive = false; continue; }
        const float t = (float)(el / HUD_POP_MS);
        const int alpha = t < .68f ? 255 : (int)std::min(std::max((1.f - (t - .68f) / .32f) * 255.f, 0.f), 255.f);
        const float scale = t < .18f ? 1.24f - .24f * (t / .18f) : 1.f;
        const float size = baseSize * scale, dy = -28.f * t;
        const uint32_t fill = (p.color & 0x00FFFFFFu) | ((uint32_t)alpha << IM_COL32_A_SHIFT);
        const uint32_t out = IM_COL32(0, 0, 0, (int)(alpha * .92f));
        hudText(dl, font, size, p.x, p.y + dy, fill, out, p.text.c_str());
    }
}

/** Toạ độ ô vật phẩm P1..P4 trong hệ quy chiếu 448x224 (giống ITEM_SLOTS bên Android). */
static void hudItemSlot(int profile, int p, float& ox, float& oy) {
    static const float DEF[4][2] = {{196, 9}, {418, 9}, {180, 194}, {430, 194}};
    static const float PLUS[4][2] = {{206, 9}, {426, 9}, {206, 200}, {432, 200}};
    const float(*t)[2] = profile == IgsHud::PROF_KOV_PLUS ? PLUS : DEF;
    ox = t[p][0];
    oy = t[p][1];
}

static void hudDrawItems(ImDrawList* dl, ImFont* font, int profile, float gx, float gy, float sx, float sy) {
    const float qs = std::min(std::max(6.5f * sy, 8.5f), 12.5f);
    auto folders = IgsHud::itemFolders(profile, A.game.set());
    for (int p = 0; p < 4; ++p) {
        const int id = g_hudBuf[4 + p], qty = g_hudBuf[8 + p];
        if (id <= 0 || qty <= 0) continue;
        float cxo, cyo;
        hudItemSlot(profile, p, cxo, cyo);
        const float bw = 14.f * sx, bh = 12.f * sy;
        const float l = gx + cxo * sx, t = gy + cyo * sy, r = l + bw, b = t + bh;
        ImTextureID tex = 0;
        // icon vật phẩm đọc từ thư mục igs_items cạnh exe (chép từ assets app điện thoại). Thiếu => hiện mã vật phẩm.
        for (auto& f : folders) {
            std::string path = fba::joinPath(fba::joinPath(fba::joinPath(A.base, "igs_items"), f), std::to_string(id) + ".png");
            tex = ui::iconFile(path);
            if (tex) break;
        }
        if (tex) {
            dl->AddRectFilled(ImVec2(l, t), ImVec2(r, b), IM_COL32(10, 14, 22, 150), 0.f);   // không bo góc ô vật phẩm
            dl->AddImage(tex, ImVec2(l + 1, t + 1), ImVec2(r - 1, b - 1));
            dl->AddRect(ImVec2(l, t), ImVec2(r, b), IM_COL32(255, 255, 255, 235), 0.f, 0, 4.1f);   // viền trắng dày hơn (+3px), không bo góc
        } else {   // không có icon: hiện mã vật phẩm (giống nhánh dự phòng bên Android)
            char code[8];
            snprintf(code, sizeof code, "%02X", id);
            dl->AddRectFilled(ImVec2(l, t), ImVec2(r, b), IM_COL32(12, 24, 38, 190), 0.f);
            dl->AddRect(ImVec2(l, t), ImVec2(r, b), IM_COL32(255, 220, 120, 210), 0.f, 0, 1.f);
            hudText(dl, font, qs, (l + r) * .5f, (t + b) * .5f - qs * .5f, IM_COL32_WHITE, IM_COL32(0, 0, 0, 235), code);
        }
        // P1/P2: số lượng dưới icon · P3/P4 (mép dưới màn hình): số lượng trên icon
        const float qy = p < 2 ? b + 1.f : t - qs - 2.f;
        hudText(dl, font, qs, (l + r) * .5f, qy, IM_COL32_WHITE, IM_COL32(0, 0, 0, 235), std::to_string(qty).c_str());
    }
}

/** Vẽ toàn bộ HUD lên khung hình game (gọi trong lớp phủ khi đang chơi). */
static void uiIgsHud() {
    if (!g_hudHas || A.screen != App::PLAYING) return;
    const float gx = g_gameRect.x, gy = g_gameRect.y, gw = g_gameRect.w, gh = g_gameRect.h;
    if (gw <= 16.f || gh <= 16.f) return;
    FrameInfo fi = Engine::get().frameInfo();
    const float fw = fi.w > 0 ? (float)fi.w : 448.f, fh = fi.h > 0 ? (float)fi.h : 224.f;
    const float sx = gw / fw, sy = gh / fh;
    const int profile = g_hudBuf[2];
    if (profile <= 0) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImFont* font = ui::fontSmall() ? ui::fontSmall() : ImGui::GetFont();
    dl->PushClipRect(ImVec2(gx, gy), ImVec2(gx + gw, gy + gh), true);
    if (A.hudHp) hudDrawEnemyBars(dl, font, gx, gy, gw, gh, sx, sy);
    if (A.hudDmg) hudDrawPops(dl, font, now());
    if (A.hudItem && IgsHud::supportsItems(profile)) hudDrawItems(dl, font, profile, gx, gy, sx, sy);
    dl->PopClipRect();
}
