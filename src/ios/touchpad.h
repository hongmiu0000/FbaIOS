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
    enum Id { STICK, FIRE_A, FIRE_B, FIRE_C, FIRE_D, FIRE_E, FIRE_F, COIN, START, MENU, PLAYER, TURBO, COUNT };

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

private:
    struct Ctrl { Id id; float cx = 0, cy = 0, r = 0; bool down = false; };
    struct Tex { SDL_Texture* t = nullptr; int w = 0, h = 0; };
    const Tex* img(const std::string& name) const;
    bool inside(const Ctrl& c, float x, float y, float slack) const;
    void updateStick(float x, float y);
    void recalcDown();

    std::map<std::string, Tex> tex_;
    std::vector<Ctrl> ctrls_;
    int w_ = 0, h_ = 0, fire_ = 4;
    bool showFire_ = true, online_ = false;
    // ngón tay -> phím đang giữ (STICK theo dõi riêng để kéo được)
    std::map<SDL_FingerID, std::vector<Id>> fingers_;
    SDL_FingerID stickFinger_ = -1;
    bool stickHeld_ = false;
    float knobX_ = 0, knobY_ = 0;
    uint32_t stickBits_ = 0;
    bool taps_[COUNT] = {};
};

}  // namespace fba
