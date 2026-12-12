// Phím ảo cảm ứng cho iOS (giống PadView bên Android): cần gạt trái, nút bắn phải dưới, BẮT ĐẦU / BỎ XU / MENU góc trái trên,
// nút PL (đổi vị trí online) + AUTO góc phải trên. Ảnh lấy từ skin (cùng định dạng thư mục skin Android: ANALOG.png, BUTTON_A.png…).
#pragma once
#include <SDL.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace fba {

class TouchPad {
public:
    enum Id { STICK, FIRE_A, FIRE_B, FIRE_C, FIRE_D, FIRE_E, FIRE_F, COIN, START, MENU, PLAYER, TURBO,
              COMBO_0, COMBO_1, COMBO_2, COMBO_3, COMBO_4,                  // phím gộp (giống Android: ô trống thì không có nút)
              MACRO_0, MACRO_1, MACRO_2, MACRO_3, MACRO_4, MACRO_5,         // nút chạy macro
              FIRE_G, FIRE_H,                                                // nút bắn 7, 8 (PS1 L2 / R2) — thêm cuối để bố cục đã lưu không lệch
              SPEED,                                                         // nút tăng tốc x1→x8 (thêm cuối để bố cục đã lưu không lệch)
              COUNT };
    static bool isPill(int id) { return (id >= COIN && id <= TURBO) || id == SPEED; }
    static bool isMacro(int id) { return id >= MACRO_0 && id < MACRO_0 + 6; }
    /** Id => số thứ tự nút bắn 0..7, không phải nút bắn => -1. */
    static int fireIndex(int id) { return id >= FIRE_A && id <= FIRE_F ? id - FIRE_A : id == FIRE_G ? 6 : id == FIRE_H ? 7 : -1; }
    static Id fireId(int i) { return i < 6 ? (Id)(FIRE_A + i) : i == 6 ? FIRE_G : FIRE_H; }
    static constexpr int COMBOS = 5, MACROS = 6;

    /** Nạp skin: thư mục skin chọn (Documents/skins/<tên>) rồi skin đi kèm (data/skins/<tên>), thiếu ảnh lấy data/skins/default. */
    void loadSkin(SDL_Renderer* ren, const std::vector<std::string>& dirs);
    /** Sắp xếp lại theo kích thước màn (điểm ảnh thật) + số nút bắn của game. */
    void layout(int w, int h, int fire, float sizeScale);
    /** Sự kiện chạm (SDL_FINGER*). true = ngón tay đang ở trên phím ảo (đừng chuyển cho giao diện). */
    bool handle(const SDL_Event& e);
    /** Toạ độ (điểm ảnh thật) có trúng phím ảo nào không (để bỏ qua chuột giả lập từ ngón tay). */
    bool hit(float x, float y) const;
    /** Bit nút logic (B_UP…B_F) đang bấm. */
    uint32_t mask() const;
    /** Nút bấm một lần (MENU / PLAYER / TURBO): trả về rồi xoá. */
    bool takeTap(Id id);
    void draw(SDL_Renderer* ren, float alpha, bool online, bool turboOn, int player) const;
    void releaseAll();
    bool empty() const { return tex_.empty(); }
    void setShowFire(bool on) { showFire_ = on; }
    void setOnline(bool on) { online_ = on; }
    /** Tốc độ game hiện tại (1/2/4/8) để vẽ chữ "x2" trên nút tăng tốc. */
    void setSpeed(int s) { speed_ = s < 1 ? 1 : s; }
    /** Ảnh riêng cho nút bắn (OpenBOR: BUTTON_OB_1..4); rỗng = BUTTON_A..F. */
    void setFireImages(const std::vector<std::string>& names) { fireImg_ = names; }
    /** Chữ cho nút bắn khi skin không có ảnh ở setFireImages (NES TB / TA, SNES X / Y / L / R) => BUTTON_BLANK + chữ. */
    void setFireLabels(const std::vector<std::string>& labels) { fireLbl_ = labels; }
    /** Máy nhà (NES / SNES): nút Xu dùng ảnh BUTTON_SELECT nếu skin có. */
    void setCoinSelect(bool on) { coinSelect_ = on; }
    /** Màn hình dọc: đáy hình game (điểm ảnh thật) => hàng BẮT ĐẦU / XU / MENU / PL / AUTO đặt ngay dưới hình. 0 = ngang. */
    void setPortraitTop(float y) { portTop_ = y; }
    /** Phím gộp (bit nút logic, 0 = ô trống) + tên macro. Đổi thì gọi layout lại. */
    void setExtras(const std::vector<uint32_t>& combos, const std::vector<std::string>& macros) { combos_ = combos; macros_ = macros; }
    /** Chữ cần ghi lên nút (phím gộp không có ảnh riêng, macro) — toạ độ điểm ảnh thật. */
    struct Label { float x, y, r; std::string text; bool down; };
    std::vector<Label> labels() const;

    // ---- chỉnh phím ảo (giống Android): kéo để dời, chọn nút rồi đổi cỡ, hoàn tác, mặc định ----
    void setEditing(bool on) { editing_ = on; sel_ = -1; dragF_ = -1; releaseAll(); }
    bool editing() const { return editing_; }
    /** Vị trí / cỡ đã chỉnh (theo tỉ lệ màn hình) — lưu trong fbapc.ini theo số nút bắn của game. */
    std::string save() const;
    void load(const std::string& s);
    bool hasSelection() const { return sel_ >= 0; }
    std::string selectedName() const;
    float selectedScale() const;
    void setSelectedScale(float s);
    void pushUndo();
    bool undo();
    int undoCount() const { return (int)undo_.size(); }
    void resetLayout();

private:
    struct Ctrl { Id id; float cx = 0, cy = 0, r = 0; bool down = false; float baseR = 0; };
    struct Saved { float nx = 0, ny = 0, s = 1; };
    void applyOverrides();
    bool editHandle(const SDL_Event& e);
    Ctrl* find(int id);
    struct Tex { SDL_Texture* t = nullptr; int w = 0, h = 0; };
    const Tex* img(const std::string& name) const;
    bool inside(const Ctrl& c, float x, float y, float slack) const;
    void updateStick(float x, float y);
    void recalcDown();

    std::map<std::string, Tex> tex_;
    std::vector<Ctrl> ctrls_;
    int w_ = 0, h_ = 0, fire_ = 4;
    bool showFire_ = true, online_ = false;
    int speed_ = 1;   // tốc độ game hiện tại (vẽ "x2" trên nút SPEED)
    std::vector<std::string> fireImg_, fireLbl_;
    bool coinSelect_ = false;
    float portTop_ = 0;
    std::string fireImage(int fi, bool* blank) const;
    std::vector<uint32_t> combos_;
    std::vector<std::string> macros_;
    std::string comboImage(uint32_t m) const;
    std::string comboText(uint32_t m) const;
    // ngón tay -> phím đang giữ (STICK theo dõi riêng để kéo được)
    std::map<SDL_FingerID, std::vector<Id>> fingers_;
    SDL_FingerID stickFinger_ = -1;
    bool stickHeld_ = false;
    float knobX_ = 0, knobY_ = 0;
    uint32_t stickBits_ = 0;
    bool taps_[COUNT] = {};
    std::map<int, Saved> ov_;                 // id -> vị trí / cỡ đã chỉnh
    std::vector<std::map<int, Saved>> undo_;
    std::vector<Ctrl> defaults_;              // bố cục mặc định (để "Mặc định" và tính cỡ gốc)
    bool editing_ = false;
    int sel_ = -1;
    SDL_FingerID dragF_ = -1;
    float dragDx_ = 0, dragDy_ = 0;
};

}  // namespace fba
