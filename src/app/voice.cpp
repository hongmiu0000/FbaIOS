#include "voice.h"

#include <opus.h>

#include <algorithm>
#include <chrono>
#include <cstring>

#include "../core/plat.h"
#include "util.h"

#ifndef _WIN32
#include <arpa/inet.h>
#include <netdb.h>
#endif

namespace fba {

namespace {
constexpr int RATE = 16000, FRAME = 320;   // 20 ms
int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace

void VoiceChat::start(const std::string& host, int udpPort, uint32_t token, int tcpPort) {
    stop();
    if (udpPort <= 0 && tcpPort <= 0) return;
    netInit();
    host_ = host; udpPort_ = udpPort; tcpPort_ = tcpPort; token_ = token;
    running_ = true;
    // đường UDP
    if (udpPort_ > 0) {
        addrinfo hints{}, *res = nullptr;
        hints.ai_socktype = SOCK_DGRAM;
        hints.ai_family = AF_INET;
        if (getaddrinfo(host_.c_str(), std::to_string(udpPort_).c_str(), &hints, &res) == 0 && res) {
            udp_ = (int)socket(res->ai_family, SOCK_DGRAM, IPPROTO_UDP);
            udpAddr_.assign((uint8_t*)res->ai_addr, (uint8_t*)res->ai_addr + res->ai_addrlen);
            freeaddrinfo(res);
            if (udp_ >= 0) sock_rcv_timeout(udp_, 300);
        }
    }
    if (udp_ >= 0) {
        rx_ = std::thread([this] { recvLoop(); });
        ka_ = std::thread([this] { keepAlive(); });
    }
    if (tcpPort_ > 0) tcpTh_ = std::thread([this] { tcpLoop(); });
    // loa: 16 kHz mono, trộn tiếng mọi người
    SDL_AudioSpec want{}, have{};
    want.freq = RATE; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 512;
    want.callback = playCb; want.userdata = this;
    play_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (play_) SDL_PauseAudioDevice(play_, 0);
}

void VoiceChat::stop() {
    if (!running_.exchange(false)) return;
    talking_ = false;
    if (cap_) { SDL_CloseAudioDevice(cap_); cap_ = 0; }
    if (play_) { SDL_CloseAudioDevice(play_); play_ = 0; }
    if (udp_ >= 0) { sock_close(udp_); }
    int t = tcp_.exchange(-1);
    if (t >= 0) { shutdownSocket(t); sock_close(t); }
    if (rx_.joinable()) rx_.join();
    if (ka_.joinable()) ka_.join();
    if (tcpTh_.joinable()) tcpTh_.join();
    udp_ = -1;
    {
        std::lock_guard<std::mutex> lk(peerMu_);
        for (auto& [k, p] : peers_) if (p.dec) opus_decoder_destroy((OpusDecoder*)p.dec);
        peers_.clear();
    }
    if (enc_) { opus_encoder_destroy((OpusEncoder*)enc_); enc_ = nullptr; }
}

void VoiceChat::keepAlive() {
    uint8_t h[10] = {'F', 'V', 2, 0, (uint8_t)token_, (uint8_t)(token_ >> 8), (uint8_t)(token_ >> 16), (uint8_t)(token_ >> 24), 0, 0};
    while (running_.load()) {
        sendto((decltype(socket(0, 0, 0)))udp_, (const char*)h, 10, 0, (const sockaddr*)udpAddr_.data(), (int)udpAddr_.size());
        udpOk_ = nowMs() - udpAckAt_.load() < 6000;
        for (int i = 0; i < 20 && running_.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

void VoiceChat::recvLoop() {
    uint8_t b[1500];
    while (running_.load()) {
        int n = (int)recv((decltype(socket(0, 0, 0)))udp_, (char*)b, sizeof b, 0);
        if (n <= 0) continue;
        if (n >= 3 && b[0] == 'F' && b[1] == 'V') {
            if (b[2] == 3) { udpAckAt_ = nowMs(); udpOk_ = true; }
            else if (b[2] == 1 && n > 10) playFrame(b[3], b[8] | (b[9] << 8), b + 10, n - 10);
        }
    }
}

void VoiceChat::tcpLoop() {
    int backoff = 1000;
    while (running_.load()) {
        std::string err;
        int fd = tcpConnect(host_ + ":" + std::to_string(tcpPort_), err, 5000);
        if (fd >= 0) {
            tcp_ = fd;
            uint8_t hello[9] = {5, 0, 0, 0, 58, (uint8_t)token_, (uint8_t)(token_ >> 8), (uint8_t)(token_ >> 16), (uint8_t)(token_ >> 24)};
            { std::lock_guard<std::mutex> lk(tcpSendMu_); ::send((decltype(socket(0, 0, 0)))fd, (const char*)hello, 9, MSG_NOSIGNAL); }
            tcpOk_ = true;
            backoff = 1000;
            std::vector<uint8_t> f;
            while (running_.load() && readFrame(fd, f, 4096)) {
                // [59][who][seq lo][seq hi][opus…]
                if (f.size() > 4 && f[0] == 59) playFrame(f[1], f[2] | (f[3] << 8), f.data() + 4, (int)f.size() - 4);
            }
            tcpOk_ = false;
            int old = tcp_.exchange(-1);
            if (old >= 0) sock_close(old);
        }
        for (int i = 0; i < backoff / 100 && running_.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        backoff = std::min(backoff * 2, 10000);
    }
}

void VoiceChat::sendVoice(const uint8_t* opus, int len) {
    seq_ = (uint16_t)(seq_ + 1);
    bool udp = udpOk_.load();
    if ((udp || !tcpOk_.load()) && udp_ >= 0) {
        std::vector<uint8_t> pk(10 + len);
        pk[0] = 'F'; pk[1] = 'V'; pk[2] = 1; pk[3] = 0;
        pk[4] = (uint8_t)token_; pk[5] = (uint8_t)(token_ >> 8); pk[6] = (uint8_t)(token_ >> 16); pk[7] = (uint8_t)(token_ >> 24);
        pk[8] = (uint8_t)seq_; pk[9] = (uint8_t)(seq_ >> 8);
        memcpy(pk.data() + 10, opus, len);
        sendto((decltype(socket(0, 0, 0)))udp_, (const char*)pk.data(), (int)pk.size(), 0, (const sockaddr*)udpAddr_.data(), (int)udpAddr_.size());
        if (udp) return;
    }
    int fd = tcp_.load();
    if (fd < 0) return;
    std::vector<uint8_t> b(4 + 3 + len);
    uint32_t n = (uint32_t)len + 3;
    b[0] = (uint8_t)n; b[1] = (uint8_t)(n >> 8); b[2] = (uint8_t)(n >> 16); b[3] = (uint8_t)(n >> 24);
    b[4] = 59; b[5] = (uint8_t)seq_; b[6] = (uint8_t)(seq_ >> 8);
    memcpy(b.data() + 7, opus, len);
    std::lock_guard<std::mutex> lk(tcpSendMu_);
    ::send((decltype(socket(0, 0, 0)))fd, (const char*)b.data(), (int)b.size(), MSG_NOSIGNAL);
}

void VoiceChat::playFrame(int who, int seq, const uint8_t* data, int len) {
    {
        std::lock_guard<std::mutex> lk(mutedMu);
        if (muteAll.load() || muted.count(who)) return;
    }
    std::lock_guard<std::mutex> lk(peerMu_);
    Peer& p = peers_[who];
    if (!p.dec) {
        int e = 0;
        p.dec = opus_decoder_create(RATE, 1, &e);
        if (!p.dec) return;
    }
    if (p.lastSeq >= 0) {
        int d = (seq - p.lastSeq) & 0xFFFF;
        if (d == 0 || d > 0x8000) return;              // gói cũ / trùng
        if (d > 1 && d < 5) {                          // mất gói: để Opus tự che
            int16_t plc[FRAME];
            for (int k = 1; k < d; ++k) {
                int m = opus_decode((OpusDecoder*)p.dec, nullptr, 0, plc, FRAME, 0);
                if (m > 0) p.buf.insert(p.buf.end(), plc, plc + m);
            }
        }
    }
    p.lastSeq = seq;
    int16_t pcm[FRAME * 3];
    int m = opus_decode((OpusDecoder*)p.dec, data, len, pcm, FRAME * 3, 0);
    if (m <= 0) return;
    p.buf.insert(p.buf.end(), pcm, pcm + m);
    while (p.buf.size() > (size_t)RATE * 2 / 5) p.buf.pop_front();   // trễ quá 400 ms: bỏ bớt
    p.lastHeard = SDL_GetTicks();
}

void VoiceChat::playCb(void* self, Uint8* stream, int len) {
    auto* v = (VoiceChat*)self;
    int n = len / 2;
    auto* out = (int16_t*)stream;
    std::vector<int> mix(n, 0);
    {
        std::lock_guard<std::mutex> lk(v->peerMu_);
        for (auto& [who, p] : v->peers_) {
            if (!p.primed) { if (p.buf.size() < (size_t)FRAME * 3) continue; p.primed = true; }   // đệm 60 ms chống giật
            int k = 0;
            for (; k < n && !p.buf.empty(); ++k) { mix[k] += p.buf.front(); p.buf.pop_front(); }
            if (p.buf.empty()) p.primed = false;
        }
    }
    float vol = v->volume;
    for (int i = 0; i < n; ++i) out[i] = (int16_t)std::max(-32768, std::min(32767, (int)(mix[i] * vol)));
}

std::vector<int> VoiceChat::speaking() {
    std::vector<int> r;
    uint32_t now = SDL_GetTicks();
    std::lock_guard<std::mutex> lk(peerMu_);
    for (auto& [who, p] : peers_) if (p.lastHeard && now - p.lastHeard < 600) r.push_back(who);
    return r;
}

bool VoiceChat::startTalk() {
    if (!running_.load()) return false;
    if (talking_.load()) return true;
    if (!enc_) {
        int e = 0;
        enc_ = opus_encoder_create(RATE, 1, OPUS_APPLICATION_VOIP, &e);
        if (!enc_) { std::lock_guard<std::mutex> lk(mu_); err_ = "Không tạo được bộ nén giọng Opus"; return false; }
        opus_encoder_ctl((OpusEncoder*)enc_, OPUS_SET_BITRATE(20000));
    }
    if (!cap_) {
        SDL_AudioSpec want{}, have{};
        want.freq = RATE; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = FRAME;
        want.callback = captureCb; want.userdata = this;
        cap_ = SDL_OpenAudioDevice(nullptr, 1, &want, &have, 0);
        if (!cap_) {
            std::lock_guard<std::mutex> lk(mu_);
            err_ = std::string("Không mở được micro: ") + SDL_GetError();
            return false;
        }
    }
    capBuf_.clear();
    talking_ = true;
    SDL_PauseAudioDevice(cap_, 0);
    return true;
}

void VoiceChat::stopTalk() {
    talking_ = false;
    micLevel_ = 0;
    if (cap_) SDL_PauseAudioDevice(cap_, 1);
}

void VoiceChat::feedPcm(const int16_t* pcm, int n) {
    if (!enc_) {
        int e = 0;
        enc_ = opus_encoder_create(RATE, 1, OPUS_APPLICATION_VOIP, &e);
        if (!enc_) return;
        opus_encoder_ctl((OpusEncoder*)enc_, OPUS_SET_BITRATE(20000));
    }
    talking_ = true;
    onCapture(pcm, n);
}

void VoiceChat::captureCb(void* self, Uint8* stream, int len) { ((VoiceChat*)self)->onCapture((const int16_t*)stream, len / 2); }

void VoiceChat::onCapture(const int16_t* s, int n) {
    if (!talking_.load() || !enc_) return;
    capBuf_.insert(capBuf_.end(), s, s + n);
    while (capBuf_.size() >= (size_t)FRAME) {
        int peak = 0;
        for (int i = 0; i < FRAME; ++i) peak = std::max(peak, std::abs((int)capBuf_[i]));
        micLevel_ = peak;
        uint8_t out[500];
        int m = opus_encode((OpusEncoder*)enc_, capBuf_.data(), FRAME, out, sizeof out);
        capBuf_.erase(capBuf_.begin(), capBuf_.begin() + FRAME);
        if (m > 0) sendVoice(out, m);
    }
}

}  // namespace fba
