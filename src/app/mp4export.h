// Xuất video MP4 (H.264 + AAC) bằng Media Foundation có sẵn trong Windows 7+ (không cần ffmpeg).
#pragma once
#include <cstdint>
#include <string>

namespace fba {

class Mp4Writer {
public:
    ~Mp4Writer() { close(); }
    /** w, h chẵn; fps vd 59.63; rate = tần số âm thanh (44100 / 48000). */
    bool open(const std::string& path, int w, int h, double fps, int rate, std::string& err);
    /** Ảnh I420 w×h + n khung âm thanh stereo int16. */
    bool frame(const uint8_t* i420, const int16_t* audio, int n);
    bool close();
    bool isOpen() const { return impl_ != nullptr; }

private:
    void* impl_ = nullptr;
};

}  // namespace fba
