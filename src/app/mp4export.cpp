#include "mp4export.h"

#ifdef _WIN32
#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "../core/plat.h"

namespace fba {

namespace {
struct Impl {
    IMFSinkWriter* w = nullptr;
    DWORD vs = 0, as = 0;
    int W = 0, H = 0, rate = 48000;
    LONGLONG vt = 0, at = 0, frameDur = 0;
    long long frames = 0, samples = 0;
    double fps = 60;
    bool mfUp = false;
};

template <class T> void rel(T*& p) { if (p) { p->Release(); p = nullptr; } }

// Nạp Media Foundation lúc cần (Windows bản N không có sẵn => app vẫn chạy, chỉ báo không xuất được video)
struct MF {
    HRESULT(WINAPI* Startup)(ULONG, DWORD) = nullptr;
    HRESULT(WINAPI* Shutdown)() = nullptr;
    HRESULT(WINAPI* CreateAttributes)(IMFAttributes**, UINT32) = nullptr;
    HRESULT(WINAPI* CreateMediaType)(IMFMediaType**) = nullptr;
    HRESULT(WINAPI* CreateMemoryBuffer)(DWORD, IMFMediaBuffer**) = nullptr;
    HRESULT(WINAPI* CreateSample)(IMFSample**) = nullptr;
    HRESULT(WINAPI* CreateSinkWriterFromURL)(LPCWSTR, IMFByteStream*, IMFAttributes*, IMFSinkWriter**) = nullptr;
    bool ok = false;
};
MF& mf() {
    static MF m;
    static bool tried = false;
    if (tried) return m;
    tried = true;
    HMODULE p = LoadLibraryW(L"mfplat.dll"), rw = LoadLibraryW(L"mfreadwrite.dll");
    if (!p || !rw) return m;
    m.Startup = (decltype(m.Startup))GetProcAddress(p, "MFStartup");
    m.Shutdown = (decltype(m.Shutdown))GetProcAddress(p, "MFShutdown");
    m.CreateAttributes = (decltype(m.CreateAttributes))GetProcAddress(p, "MFCreateAttributes");
    m.CreateMediaType = (decltype(m.CreateMediaType))GetProcAddress(p, "MFCreateMediaType");
    m.CreateMemoryBuffer = (decltype(m.CreateMemoryBuffer))GetProcAddress(p, "MFCreateMemoryBuffer");
    m.CreateSample = (decltype(m.CreateSample))GetProcAddress(p, "MFCreateSample");
    m.CreateSinkWriterFromURL = (decltype(m.CreateSinkWriterFromURL))GetProcAddress(rw, "MFCreateSinkWriterFromURL");
    m.ok = m.Startup && m.Shutdown && m.CreateAttributes && m.CreateMediaType && m.CreateMemoryBuffer && m.CreateSample && m.CreateSinkWriterFromURL;
    return m;
}
}  // namespace

bool Mp4Writer::open(const std::string& path, int W, int H, double fps, int rate, std::string& err) {
    close();
    auto* im = new Impl();
    im->W = W; im->H = H; im->fps = fps > 1 ? fps : 60; im->rate = (rate == 44100) ? 44100 : 48000;
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (!mf().ok) { err = "Máy không có Media Foundation (Windows bản N cần cài Media Feature Pack)"; delete im; return false; }
    HRESULT hr = mf().Startup(MF_VERSION, 0);
    if (FAILED(hr)) { err = "Máy không có Media Foundation (Windows N cần cài Media Feature Pack)"; delete im; return false; }
    im->mfUp = true;
    IMFAttributes* attr = nullptr;
    mf().CreateAttributes(&attr, 1);
    if (attr) attr->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    hr = mf().CreateSinkWriterFromURL(plat_widen(path).c_str(), nullptr, attr, &im->w);
    rel(attr);
    if (FAILED(hr)) { err = "Không tạo được file video"; mf().Shutdown(); delete im; return false; }
    UINT32 fn = (UINT32)std::lround(im->fps * 1000), fd = 1000;
    im->frameDur = (LONGLONG)(10000000.0 / im->fps);
    // ---- hình: H.264
    IMFMediaType *out = nullptr, *in = nullptr;
    mf().CreateMediaType(&out);
    out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    out->SetUINT32(MF_MT_AVG_BITRATE, (UINT32)std::max(2000000, W * H * 8));
    out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    MFSetAttributeSize(out, MF_MT_FRAME_SIZE, W, H);
    MFSetAttributeRatio(out, MF_MT_FRAME_RATE, fn, fd);
    MFSetAttributeRatio(out, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    hr = im->w->AddStream(out, &im->vs);
    rel(out);
    if (SUCCEEDED(hr)) {
        mf().CreateMediaType(&in);
        in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_I420);
        in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        MFSetAttributeSize(in, MF_MT_FRAME_SIZE, W, H);
        MFSetAttributeRatio(in, MF_MT_FRAME_RATE, fn, fd);
        MFSetAttributeRatio(in, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        hr = im->w->SetInputMediaType(im->vs, in, nullptr);
        rel(in);
    }
    if (FAILED(hr)) { err = "Máy không có bộ nén video H.264"; rel(im->w); mf().Shutdown(); delete im; return false; }
    // ---- tiếng: AAC 128 kbit/s
    mf().CreateMediaType(&out);
    out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    out->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
    out->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    out->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, im->rate);
    out->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
    out->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 16000);
    hr = im->w->AddStream(out, &im->as);
    rel(out);
    if (SUCCEEDED(hr)) {
        mf().CreateMediaType(&in);
        in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        in->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        in->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        in->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, im->rate);
        in->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        in->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
        in->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, im->rate * 4);
        hr = im->w->SetInputMediaType(im->as, in, nullptr);
        rel(in);
    }
    if (FAILED(hr)) { err = "Máy không có bộ nén âm thanh AAC"; rel(im->w); mf().Shutdown(); delete im; return false; }
    if (FAILED(im->w->BeginWriting())) { err = "Không bắt đầu ghi video được"; rel(im->w); mf().Shutdown(); delete im; return false; }
    impl_ = im;
    return true;
}

bool Mp4Writer::frame(const uint8_t* i420, const int16_t* audio, int n) {
    auto* im = (Impl*)impl_;
    if (!im) return false;
    DWORD vlen = (DWORD)(im->W * im->H * 3 / 2);
    IMFMediaBuffer* buf = nullptr;
    if (FAILED(mf().CreateMemoryBuffer(vlen, &buf))) return false;
    BYTE* p = nullptr;
    buf->Lock(&p, nullptr, nullptr);
    memcpy(p, i420, vlen);
    buf->Unlock();
    buf->SetCurrentLength(vlen);
    IMFSample* s = nullptr;
    mf().CreateSample(&s);
    s->AddBuffer(buf);
    LONGLONG t = (LONGLONG)(im->frames * 10000000.0 / im->fps);
    LONGLONG t2 = (LONGLONG)((im->frames + 1) * 10000000.0 / im->fps);
    s->SetSampleTime(t);
    s->SetSampleDuration(t2 - t);
    HRESULT hr = im->w->WriteSample(im->vs, s);
    rel(s); rel(buf);
    im->frames++;
    if (FAILED(hr)) return false;
    if (n > 0 && audio) {
        DWORD alen = (DWORD)n * 4;
        if (FAILED(mf().CreateMemoryBuffer(alen, &buf))) return false;
        buf->Lock(&p, nullptr, nullptr);
        memcpy(p, audio, alen);
        buf->Unlock();
        buf->SetCurrentLength(alen);
        mf().CreateSample(&s);
        s->AddBuffer(buf);
        LONGLONG at = im->samples * 10000000LL / im->rate;
        LONGLONG ad = (LONGLONG)n * 10000000LL / im->rate;
        s->SetSampleTime(at);
        s->SetSampleDuration(ad);
        hr = im->w->WriteSample(im->as, s);
        rel(s); rel(buf);
        im->samples += n;
        if (FAILED(hr)) return false;
    }
    return true;
}

bool Mp4Writer::close() {
    auto* im = (Impl*)impl_;
    if (!im) return true;
    impl_ = nullptr;
    bool ok = im->w && SUCCEEDED(im->w->Finalize());
    rel(im->w);
    if (im->mfUp) mf().Shutdown();
    delete im;
    return ok;
}

}  // namespace fba

#else

namespace fba {
bool Mp4Writer::open(const std::string&, int, int, double, int, std::string& err) { err = "Xuất video chỉ có trên Windows"; return false; }
bool Mp4Writer::frame(const uint8_t*, const int16_t*, int) { return false; }
bool Mp4Writer::close() { return true; }
}  // namespace fba

#endif
