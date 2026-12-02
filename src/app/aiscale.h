// "AI nhẹ" cho bản PC: phóng to khung hình x2 bằng nội suy theo hướng cạnh (cùng thuật toán shader AI_MODE
// trong renderer.cpp của app Android), chạy trên CPU nhiều luồng. Sau đó SDL phóng tiếp lên cửa sổ bằng bilinear.
#pragma once
#include <cstdint>
#include <vector>

namespace AiScale {
/** src: w x h điểm ảnh XRGB8888; dst nhận (w*2) x (h*2). */
void upscale2x(const uint32_t* src, int w, int h, std::vector<uint32_t>& dst);
}
