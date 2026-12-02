#include "app/aiscale.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace AiScale {
namespace {

inline float lanc(float d2) {             // xấp xỉ Lanczos2 theo bình phương khoảng cách (0..4), giống shader
    float a = 0.4f * d2 - 1.f;
    float b = 0.25f * d2 - 1.f;
    return (1.5625f * a * a - 0.5625f) * b * b;
}
inline float smoothstep(float e0, float e1, float x) {
    float t = std::min(std::max((x - e0) / (e1 - e0), 0.f), 1.f);
    return t * t * (3.f - 2.f * t);
}

struct Job {
    const uint32_t* src; int w, h;
    uint32_t* dst;
    const float* lum;   // độ sáng từng texel (0..1)
};

// nhân Lanczos đẳng hướng cho 4 vị trí lệch (x2: f = 0.25 / 0.75) — dùng ở vùng phẳng (không có cạnh rõ)
float g_iso[4][16];
std::once_flag g_isoOnce;
void initIso() {
    for (int q = 0; q < 4; ++q) {
        float fx = (q & 1) ? 0.25f : 0.75f, fy = (q & 2) ? 0.25f : 0.75f;   // qx = 0 => f = 0.75, qx = 1 => f = 0.25
        float s = 0;
        for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) {
            float ox = x - 1 - fx, oy = y - 1 - fy;
            float wt = lanc(std::min(ox * ox + oy * oy, 4.f));
            g_iso[q][y * 4 + x] = wt; s += wt;
        }
        for (int k = 0; k < 16; ++k) g_iso[q][k] /= s;
    }
}

void rows(const Job& j, int y0, int y1) {
    const int w = j.w, h = j.h, W = w * 2;
    for (int sy = y0; sy < y1; ++sy) {
        for (int sx = 0; sx < w; ++sx) {
            // mỗi texel nguồn sinh 4 điểm ảnh đích; điểm đích (2sx+qx, 2sy+qy) có p = (sx + 0.25/0.75) - 0.5
            for (int q = 0; q < 4; ++q) {
                int qx = q & 1, qy = q >> 1;
                // p = texel - 0.5 ; texel = sx + (qx ? 0.75 : 0.25)
                float px = sx + (qx ? 0.25f : -0.25f), py = sy + (qy ? 0.25f : -0.25f);
                int ix = (int)std::floor(px), iy = (int)std::floor(py);
                float fx = px - ix, fy = py - iy;
                uint32_t t[16];
                float l[16];
                for (int y = 0; y < 4; ++y) {
                    int yy = std::min(std::max(iy + y - 1, 0), h - 1);
                    for (int x = 0; x < 4; ++x) {
                        int xx = std::min(std::max(ix + x - 1, 0), w - 1);
                        t[y * 4 + x] = j.src[yy * w + xx];
                        l[y * 4 + x] = j.lum[yy * w + xx];
                    }
                }
                uint32_t out;
                uint32_t c5 = t[5] & 0xFFFFFF, c6 = t[6] & 0xFFFFFF, c9 = t[9] & 0xFFFFFF, c10 = t[10] & 0xFFFFFF;
                if (c5 == c6 && c5 == c9 && c5 == c10) {
                    out = c5;   // 4 texel giữa cùng màu => kẹp min/max ra đúng màu đó
                } else {
                    float gx0 = 0.5f * (l[6] - l[4]), gy0 = 0.5f * (l[9] - l[1]);
                    float gx1 = 0.5f * (l[7] - l[5]), gy1 = 0.5f * (l[10] - l[2]);
                    float gx2 = 0.5f * (l[10] - l[8]), gy2 = 0.5f * (l[13] - l[5]);
                    float gx3 = 0.5f * (l[11] - l[9]), gy3 = 0.5f * (l[14] - l[6]);
                    auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
                    float gxx = mix(mix(gx0 * gx0, gx1 * gx1, fx), mix(gx2 * gx2, gx3 * gx3, fx), fy);
                    float gxy = mix(mix(gx0 * gy0, gx1 * gy1, fx), mix(gx2 * gy2, gx3 * gy3, fx), fy);
                    float gyy = mix(mix(gy0 * gy0, gy1 * gy1, fx), mix(gy2 * gy2, gy3 * gy3, fx), fy);
                    float a = gxx - gyy, b = 2.f * gxy;
                    float mag = std::sqrt(a * a + b * b);
                    float tr = gxx + gyy;
                    float coh = std::min(std::max(mag / (tr + 1e-4f), 0.f), 1.f) * smoothstep(0.002f, 0.03f, tr);
                    float wt[16];
                    if (coh < 1e-3f) {
                        std::copy(g_iso[q], g_iso[q] + 16, wt);
                    } else {
                        float vx, vy;
                        if (a >= 0) { vx = a + mag; vy = b; } else { vx = b; vy = mag - a; }
                        float n = vx * vx + vy * vy;
                        if (n > 1e-12f) { n = 1.f / std::sqrt(n); vx *= n; vy *= n; } else { vx = 1; vy = 0; }
                        float wx = -vy, wy = vx;
                        float sa = 1.f + 0.5f * coh, sb = 1.f - 0.25f * coh;
                        float s = 0;
                        for (int k = 0; k < 16; ++k) {
                            float ox = (k & 3) - 1 - fx, oy = (k >> 2) - 1 - fy;
                            float da = (ox * vx + oy * vy) * sa, db = (ox * wx + oy * wy) * sb;
                            wt[k] = lanc(std::min(da * da + db * db, 4.f));
                            s += wt[k];
                        }
                        float inv = 1.f / s;
                        for (int k = 0; k < 16; ++k) wt[k] *= inv;
                    }
                    float r = 0, g = 0, bl = 0;
                    for (int k = 0; k < 16; ++k) {
                        uint32_t c = t[k];
                        r += wt[k] * ((c >> 16) & 255); g += wt[k] * ((c >> 8) & 255); bl += wt[k] * (c & 255);
                    }
                    auto ch = [&](int sh, float v) {
                        int a1 = (c5 >> sh) & 255, a2 = (c6 >> sh) & 255, a3 = (c9 >> sh) & 255, a4 = (c10 >> sh) & 255;
                        int mn = std::min(std::min(a1, a2), std::min(a3, a4)), mx = std::max(std::max(a1, a2), std::max(a3, a4));
                        int iv = (int)(v + 0.5f);
                        return (uint32_t)std::min(std::max(iv, mn), mx);
                    };
                    out = (ch(16, r) << 16) | (ch(8, g) << 8) | ch(0, bl);
                }
                j.dst[(2 * sy + qy) * W + 2 * sx + qx] = 0xFF000000u | out;
            }
        }
    }
}

// nhóm luồng cố định (không tạo luồng mới mỗi khung)
class Pool {
public:
    Pool() {
        n_ = std::max(1u, std::min(8u, std::thread::hardware_concurrency() > 1 ? std::thread::hardware_concurrency() - 1 : 1u));
        for (unsigned i = 0; i < n_; ++i) th_.emplace_back([this, i] { loop(i); });
    }
    ~Pool() {
        { std::lock_guard<std::mutex> g(m_); stop_ = true; ++gen_; }
        cv_.notify_all();
        for (auto& t : th_) t.join();
    }
    void run(const Job& j) {
        std::unique_lock<std::mutex> g(m_);
        job_ = j; pending_ = n_; ++gen_;
        cv_.notify_all();
        done_.wait(g, [this] { return pending_ == 0; });
    }
private:
    void loop(unsigned idx) {
        uint64_t seen = 0;
        for (;;) {
            Job j;
            {
                std::unique_lock<std::mutex> g(m_);
                cv_.wait(g, [&] { return gen_ != seen; });
                seen = gen_;
                if (stop_) return;
                j = job_;
            }
            int y0 = (int)((int64_t)j.h * idx / n_), y1 = (int)((int64_t)j.h * (idx + 1) / n_);
            rows(j, y0, y1);
            { std::lock_guard<std::mutex> g(m_); if (--pending_ == 0) done_.notify_all(); }
        }
    }
    unsigned n_;
    std::vector<std::thread> th_;
    std::mutex m_;
    std::condition_variable cv_, done_;
    Job job_{};
    uint64_t gen_ = 0;
    unsigned pending_ = 0;
    bool stop_ = false;
};

}  // namespace

void upscale2x(const uint32_t* src, int w, int h, std::vector<uint32_t>& dst) {
    std::call_once(g_isoOnce, initIso);
    static Pool pool;
    static std::vector<float> lum;
    if (w <= 0 || h <= 0) return;
    dst.resize((size_t)w * h * 4);
    lum.resize((size_t)w * h);
    for (size_t i = 0, n = (size_t)w * h; i < n; ++i) {
        uint32_t c = src[i];
        lum[i] = (0.299f * ((c >> 16) & 255) + 0.587f * ((c >> 8) & 255) + 0.114f * (c & 255)) * (1.f / 255.f);
    }
    pool.run(Job{src, w, h, dst.data(), lum.data()});
}

}  // namespace AiScale
