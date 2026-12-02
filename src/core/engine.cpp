#include "engine.h"

#include "plat.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <fstream>
#include <memory>
#include <sstream>

#ifdef __ANDROID__
#include <android/log.h>
#define ALOG(...) __android_log_print(ANDROID_LOG_INFO, "FbaEngine", __VA_ARGS__)
#else
#define ALOG(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)
#endif

using Clock = std::chrono::steady_clock;

static constexpr unsigned EXP = RETRO_ENVIRONMENT_EXPERIMENTAL;

Engine& Engine::get() {
    static Engine e;
    return e;
}

// ======================= callbacks tĩnh =======================
bool Engine::envCb(unsigned cmd, void* data) { return get().env(cmd, data); }
void Engine::videoCb(const void* d, unsigned w, unsigned h, size_t p) { get().onVideo(d, w, h, p); }
void Engine::audioCb(int16_t l, int16_t r) { int16_t s[2] = {l, r}; get().onAudio(s, 1); }
size_t Engine::audioBatchCb(const int16_t* d, size_t f) { get().onAudio(d, f); return f; }
void Engine::inputPollCb() {}
static constexpr int SERVICE_RESET_AT = 1;      // khởi động lại ngay khung đầu…
static constexpr int SERVICE_HOLD_AFTER = 330;  // …rồi giữ Test suốt lúc máy khởi động (lõi bật Test sau ~60 khung giữ)

int16_t Engine::inputStateCb(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port >= 4) return 0;
    if ((device & RETRO_DEVICE_MASK) != RETRO_DEVICE_JOYPAD) return 0;
    Engine& e = get();
    uint32_t m = (e.netOn_.load(std::memory_order_relaxed) || e.replayOn_.load(std::memory_order_relaxed)) ? e.netPad_[port] : e.eff_[port];
    // menu cài đặt máy: giữ Start P1 => lõi bật nút Test (fbneo-diagnostic-input = "Hold Start")
    if (port == 0 && e.service_.load(std::memory_order_relaxed) > 0) m = 1u << RETRO_DEVICE_ID_JOYPAD_START;
    if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return (int16_t)(m & 0xFFFF);
    if (id < 16) return (m >> id) & 1;
    return 0;
}
void Engine::logCb(enum retro_log_level level, const char* fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    static const char* lv[] = {"D", "I", "W", "E"};
    std::string s = std::string("[") + (level <= RETRO_LOG_ERROR ? lv[level] : "?") + "] " + buf;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    get().addLog(s);
}

void Engine::addLog(const std::string& s) {
    ALOG("%s", s.c_str());
    std::lock_guard<std::mutex> lk(logMu_);
    log_.push_back(s);
    while (log_.size() > 600) log_.pop_front();
}

std::string Engine::logText() {
    std::lock_guard<std::mutex> lk(logMu_);
    std::string out;
    for (auto& l : log_) { out += l; out += '\n'; }
    return out;
}

std::string Engine::popMessages() {
    std::lock_guard<std::mutex> lk(logMu_);
    std::string out;
    for (auto& m : msgs_) { out += m; out += '\n'; }
    msgs_.clear();
    return out;
}

// ======================= core options =======================
void Engine::upsertOption(CoreOption&& o) {
    // optMu_ phải đang được giữ
    auto it = opts_.find(o.key);
    if (it == opts_.end()) optOrder_.push_back(o.key);
    if (o.defv.empty() && !o.values.empty()) o.defv = o.values[0].first;
    opts_[o.key] = std::move(o);
}

void Engine::resetDefinitions() {
    // gọi khi core khai báo lại toàn bộ option: xoá định nghĩa cũ, GIỮ giá trị đã chọn
    optOrder_.clear();
    opts_.clear();
}

void Engine::defineOptionsV2(const retro_core_options_v2* o) {
    std::lock_guard<std::mutex> lk(optMu_);
    resetDefinitions();
    if (!o || !o->definitions) return;
    std::map<std::string, std::string> catName;
    if (o->categories)
        for (auto* c = o->categories; c->key; ++c) catName[c->key] = c->desc ? c->desc : c->key;
    for (auto* d = o->definitions; d->key; ++d) {
        CoreOption co;
        co.key = d->key;
        co.desc = d->desc ? d->desc : d->key;
        co.info = d->info ? d->info : "";
        if (d->category_key) co.category = catName.count(d->category_key) ? catName[d->category_key] : d->category_key;
        for (int i = 0; i < RETRO_NUM_CORE_OPTION_VALUES_MAX && d->values[i].value; ++i)
            co.values.push_back({d->values[i].value, d->values[i].label ? d->values[i].label : d->values[i].value});
        co.defv = d->default_value ? d->default_value : "";
        upsertOption(std::move(co));
    }
}

void Engine::defineOptionsV1(const retro_core_option_definition* d) {
    std::lock_guard<std::mutex> lk(optMu_);
    resetDefinitions();
    for (; d && d->key; ++d) {
        CoreOption co;
        co.key = d->key;
        co.desc = d->desc ? d->desc : d->key;
        co.info = d->info ? d->info : "";
        for (int i = 0; i < RETRO_NUM_CORE_OPTION_VALUES_MAX && d->values[i].value; ++i)
            co.values.push_back({d->values[i].value, d->values[i].label ? d->values[i].label : d->values[i].value});
        co.defv = d->default_value ? d->default_value : "";
        upsertOption(std::move(co));
    }
}

void Engine::defineVariables(const retro_variable* v) {
    // định dạng cũ: "Mô tả; giá trị1|giá trị2|..."
    std::lock_guard<std::mutex> lk(optMu_);
    resetDefinitions();
    for (; v && v->key; ++v) {
        CoreOption co;
        co.key = v->key;
        std::string s = v->value ? v->value : "";
        auto semi = s.find("; ");
        co.desc = semi == std::string::npos ? s : s.substr(0, semi);
        std::string rest = semi == std::string::npos ? "" : s.substr(semi + 2);
        std::stringstream ss(rest);
        std::string item;
        while (std::getline(ss, item, '|')) co.values.push_back({item, item});
        upsertOption(std::move(co));
    }
}

// Trả về con trỏ ổn định tới giá trị hiện tại của option (hoặc nullptr)
const char* Engine::currentValueLocked(const std::string& key) {
    auto v = values_.find(key);
    if (v != values_.end()) return v->second.c_str();
    auto ov = overrides_.find(key);
    if (ov != overrides_.end()) { values_[key] = ov->second; return values_[key].c_str(); }
    auto d = opts_.find(key);
    if (d != opts_.end()) { values_[key] = d->second.defv; return values_[key].c_str(); }
    return nullptr;
}

static std::string clean(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (char c : s) o += (c == '\x1f' || c == '\x1e' || c == '\x1d' || c == '\n' || c == '\r') ? ' ' : c;
    return o;
}

// Mỗi option 1 dòng: key \x1f desc \x1f category \x1f current \x1f visible(0/1) \x1f info \x1f v1\x1el1\x1dv2\x1el2...
std::string Engine::optionsToString() {
    std::lock_guard<std::mutex> lk(optMu_);
    std::string out;
    for (auto& k : optOrder_) {
        auto& o = opts_[k];
        const char* cur = currentValueLocked(k);
        out += clean(o.key) + '\x1f' + clean(o.desc) + '\x1f' + clean(o.category) + '\x1f' + clean(cur ? cur : "") + '\x1f' +
               (o.visible ? "1" : "0") + '\x1f' + clean(o.info) + '\x1f';
        for (size_t i = 0; i < o.values.size(); ++i) {
            if (i) out += '\x1d';
            out += clean(o.values[i].first) + '\x1e' + clean(o.values[i].second);
        }
        out += '\n';
    }
    return out;
}

bool Engine::setOption(const std::string& key, const std::string& value) {
    {
        std::lock_guard<std::mutex> lk(optMu_);
        values_[key] = value;
    }
    varUpdated_.store(true);
    if (updateDisplay_.callback) {
        auto cb = updateDisplay_.callback;
        runOnLoop([cb]() { cb(); return true; });
    }
    return true;
}

std::string Engine::getOption(const std::string& key) {
    std::lock_guard<std::mutex> lk(optMu_);
    const char* v = currentValueLocked(key);
    return v ? v : "";
}

std::string Engine::inputDescriptors() {
    std::lock_guard<std::mutex> lk(optMu_);
    std::string out;
    for (auto& d : descs_) out += d + '\n';
    return out;
}

// ======================= environment =======================
bool Engine::env(unsigned cmd, void* data) {
    const unsigned c = cmd & ~EXP;
    switch (c) {
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY:
            if (data) *(const char**)data = systemDir_.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            if (data) *(const char**)data = saveDir_.c_str();
            return true;
        case RETRO_ENVIRONMENT_GET_LIBRETRO_PATH:
            if (data) *(const char**)data = corePath_.c_str();
            return true;
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            unsigned f = *(const unsigned*)data;
            if (f == RETRO_PIXEL_FORMAT_0RGB1555 || f == RETRO_PIXEL_FORMAT_XRGB8888 || f == RETRO_PIXEL_FORMAT_RGB565) {
                pixFmt_ = f;
                return true;
            }
            return false;
        }
        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
            if (data) ((retro_log_callback*)data)->log = &Engine::logCb;
            return true;
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            if (data) *(bool*)data = true;
            return true;
        case RETRO_ENVIRONMENT_GET_LANGUAGE:
            if (data) *(unsigned*)data = RETRO_LANGUAGE_ENGLISH;
            return true;
        case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
            if (data) *(unsigned*)data = 2;
            return true;
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
            defineOptionsV2((const retro_core_options_v2*)data);
            return true;
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL: {
            auto* in = (const retro_core_options_v2_intl*)data;
            defineOptionsV2(in ? in->us : nullptr);
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
            defineOptionsV1((const retro_core_option_definition*)data);
            return true;
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL: {
            auto* in = (const retro_core_options_intl*)data;
            defineOptionsV1(in ? in->us : nullptr);
            return true;
        }
        case RETRO_ENVIRONMENT_SET_VARIABLES:
            defineVariables((const retro_variable*)data);
            return true;
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY: {
            auto* d = (const retro_core_option_display*)data;
            if (!d || !d->key) return true;
            std::lock_guard<std::mutex> lk(optMu_);
            auto it = opts_.find(d->key);
            if (it != opts_.end()) it->second.visible = d->visible;
            return true;
        }
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
            if (data) updateDisplay_ = *(const retro_core_options_update_display_callback*)data;
            else updateDisplay_.callback = nullptr;
            return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            auto* v = (retro_variable*)data;
            if (!v || !v->key) return false;
            std::lock_guard<std::mutex> lk(optMu_);
            const char* cur = currentValueLocked(v->key);
            if (!cur) { v->value = nullptr; return false; }
            // bản sao riêng chỉ luồng của core dùng: UI đổi option không làm hỏng con trỏ core đang giữ
            std::string& rb = retBuf_[v->key];
            rb = cur;
            v->value = rb.c_str();
            return true;
        }
        case RETRO_ENVIRONMENT_SET_VARIABLE: {
            auto* v = (const retro_variable*)data;
            if (!v) return true;  // core hỏi frontend có hỗ trợ không
            if (!v->key || !v->value) return false;
            std::lock_guard<std::mutex> lk(optMu_);
            values_[v->key] = v->value;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
            if (data) *(bool*)data = varUpdated_.exchange(false);
            return true;
        case RETRO_ENVIRONMENT_SET_ROTATION: {
            std::lock_guard<std::mutex> lk(infoMu_);
            info_.rotation = (*(const unsigned*)data) & 3;
            return true;
        }
        case RETRO_ENVIRONMENT_SET_GEOMETRY: {
            auto* g = (const retro_game_geometry*)data;
            std::lock_guard<std::mutex> lk(infoMu_);
            info_.w = g->base_width; info_.h = g->base_height;
            info_.aspect = g->aspect_ratio > 0 ? g->aspect_ratio : (g->base_height ? (float)g->base_width / g->base_height : 4.f / 3.f);
            return true;
        }
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
            auto* a = (const retro_system_av_info*)data;
            applyAvInfo(*a);
            return true;
        }
        case RETRO_ENVIRONMENT_SET_MESSAGE: {
            auto* m = (const retro_message*)data;
            if (m && m->msg) { addLog(std::string("[MSG] ") + m->msg); std::lock_guard<std::mutex> lk(logMu_); msgs_.push_back(m->msg); }
            return true;
        }
        case RETRO_ENVIRONMENT_SET_MESSAGE_EXT: {
            auto* m = (const retro_message_ext*)data;
            if (m && m->msg) {
                addLog(std::string("[MSG] ") + m->msg);
                if (m->target != RETRO_MESSAGE_TARGET_LOG) { std::lock_guard<std::mutex> lk(logMu_); msgs_.push_back(m->msg); }
            }
            return true;
        }
        case RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION:
            if (data) *(unsigned*)data = 1;
            return true;
        case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
            return true;
        case RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES:
            if (data) *(uint64_t*)data = (1 << RETRO_DEVICE_JOYPAD);
            return true;
        case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS: {
            auto* d = (const retro_input_descriptor*)data;
            std::lock_guard<std::mutex> lk(optMu_);
            descs_.clear();
            for (; d && d->description; ++d) {
                std::ostringstream ss;
                ss << d->port << '\x1f' << d->device << '\x1f' << d->index << '\x1f' << d->id << '\x1f' << clean(d->description);
                descs_.push_back(ss.str());
            }
            return true;
        }
        case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
            if (data) *(int*)data = 3;
            return true;
        case RETRO_ENVIRONMENT_GET_TARGET_REFRESH_RATE:
            if (data) *(float*)data = 60.f;
            return true;
        case RETRO_ENVIRONMENT_GET_SAVESTATE_CONTEXT:
            if (data) *(int*)data = RETRO_SAVESTATE_CONTEXT_NORMAL;
            return true;
        case RETRO_ENVIRONMENT_GET_FASTFORWARDING:
            if (data) *(bool*)data = false;
            return true;
        case RETRO_ENVIRONMENT_SHUTDOWN:
            shutdownRequested_.store(true);
            return true;
        case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO: {
            // số cổng tay cầm của game (FBNeo báo lúc nạp; mô tả phím chỉ có sau khung đầu tiên)
            int n = 0;
            for (auto* ci = (const retro_controller_info*)data; ci && ci->types && n < 16; ++ci) ++n;
            ctrlPorts_ = n;
            return true;
        }
        case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
        case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO:
        case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
        case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
        case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
        case RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY:
        case RETRO_ENVIRONMENT_SET_CONTENT_INFO_OVERRIDE:
            return true;
        default:
            // RUMBLE, VFS, DISK_CONTROL, AUDIO_BUFFER_STATUS, HW_RENDER...: không hỗ trợ
            return false;
    }
}

void Engine::applyAvInfo(const retro_system_av_info& a) {
    std::lock_guard<std::mutex> lk(infoMu_);
    info_.w = a.geometry.base_width;
    info_.h = a.geometry.base_height;
    info_.aspect = a.geometry.aspect_ratio > 0 ? a.geometry.aspect_ratio
                   : (a.geometry.base_height ? (float)a.geometry.base_width / a.geometry.base_height : 4.f / 3.f);
    if (a.timing.fps > 1) info_.fps = a.timing.fps;
    if (a.timing.sample_rate > 1000) info_.sampleRate = a.timing.sample_rate;
}

FrameInfo Engine::frameInfo() {
    std::lock_guard<std::mutex> lk(infoMu_);
    return info_;
}

// ======================= video =======================
void Engine::onVideo(const void* data, unsigned w, unsigned h, size_t pitch) {
    if (!data || data == RETRO_HW_FRAME_BUFFER_VALID || !w || !h) return;  // khung lặp lại
    back_.resize((size_t)w * h);
    uint32_t* dst = back_.data();
    const uint8_t* src = (const uint8_t*)data;
    if (pixFmt_ == RETRO_PIXEL_FORMAT_XRGB8888) {
        for (unsigned y = 0; y < h; ++y) memcpy(dst + (size_t)y * w, src + y * pitch, w * 4);
    } else if (pixFmt_ == RETRO_PIXEL_FORMAT_RGB565) {
        for (unsigned y = 0; y < h; ++y) {
            const uint16_t* s = (const uint16_t*)(src + y * pitch);
            uint32_t* d = dst + (size_t)y * w;
            for (unsigned x = 0; x < w; ++x) {
                uint16_t p = s[x];
                uint32_t r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31;
                d[x] = ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
            }
        }
    } else {  // 0RGB1555
        for (unsigned y = 0; y < h; ++y) {
            const uint16_t* s = (const uint16_t*)(src + y * pitch);
            uint32_t* d = dst + (size_t)y * w;
            for (unsigned x = 0; x < w; ++x) {
                uint16_t p = s[x];
                uint32_t r = (p >> 10) & 31, g = (p >> 5) & 31, b = p & 31;
                d[x] = ((r << 3 | r >> 2) << 16) | ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
            }
        }
    }
    std::lock_guard<std::mutex> lk(vidMu_);
    front_.swap(back_);
    fw_ = (int)w;
    fh_ = (int)h;
    ++serial_;
}

bool Engine::withFrame(uint64_t lastSerial, const std::function<void(const uint32_t*, int, int)>& fn, uint64_t& serialOut) {
    std::lock_guard<std::mutex> lk(vidMu_);
    serialOut = serial_;
    if (serial_ == lastSerial || front_.empty()) return false;
    fn(front_.data(), fw_, fh_);
    return true;
}

bool Engine::copyFrame(std::vector<uint32_t>& out, int& w, int& h) {
    std::lock_guard<std::mutex> lk(vidMu_);
    if (front_.empty()) return false;
    out = front_;
    w = fw_;
    h = fh_;
    return true;
}

// ======================= audio =======================
void Engine::onAudio(const int16_t* data, size_t frames) {
    if (replayOn_.load(std::memory_order_relaxed) && replaySpeed_.load(std::memory_order_relaxed) > 1 && running_.load()
        && !paused_.load()) return;   // xem lại tua nhanh: bỏ tiếng
    size_t head = rHead_.load(std::memory_order_relaxed);
    size_t tail = rTail_.load(std::memory_order_acquire);
    size_t space = kRing - (head - tail);
    size_t n = frames < space ? frames : space;
    for (size_t i = 0; i < n; ++i) {
        size_t idx = ((head + i) & (kRing - 1)) * 2;
        ring_[idx] = data[i * 2];
        ring_[idx + 1] = data[i * 2 + 1];
    }
    rHead_.store(head + n, std::memory_order_release);
}

size_t Engine::audioFill() const {
    return rHead_.load(std::memory_order_acquire) - rTail_.load(std::memory_order_acquire);
}

size_t Engine::pullAudio(int16_t* out, size_t frames) {
    lastPullMs_.store(nowMs());
    size_t head = rHead_.load(std::memory_order_acquire);
    size_t tail = rTail_.load(std::memory_order_relaxed);
    size_t avail = head - tail;
    // giới hạn độ trễ: nếu tồn quá nhiều (vd sau khi tạm dừng), bỏ bớt
    const size_t maxLag = (size_t)(frameInfo().sampleRate * 0.20);
    if (avail > maxLag + frames) { tail = head - maxLag; avail = maxLag; }
    size_t n = avail < frames ? avail : frames;
    const bool mute = muted_.load() || paused_.load();
    for (size_t i = 0; i < n; ++i) {
        size_t idx = ((tail + i) & (kRing - 1)) * 2;
        out[i * 2] = mute ? 0 : ring_[idx];
        out[i * 2 + 1] = mute ? 0 : ring_[idx + 1];
    }
    for (size_t i = n; i < frames; ++i) out[i * 2] = out[i * 2 + 1] = 0;
    rTail_.store(tail + n, std::memory_order_release);
    return n;
}

int64_t Engine::nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

// ======================= nạp core / game =======================
bool Engine::resolveSymbols() {
#define SYM(var, name) var = reinterpret_cast<decltype(var)>(dlsym(handle_, name)); if (!var) { addLog(std::string("[E] Thiếu hàm ") + name); return false; }
    SYM(r_set_env_, "retro_set_environment");
    SYM(r_set_video_, "retro_set_video_refresh");
    SYM(r_set_audio_, "retro_set_audio_sample");
    SYM(r_set_audio_batch_, "retro_set_audio_sample_batch");
    SYM(r_set_input_poll_, "retro_set_input_poll");
    SYM(r_set_input_state_, "retro_set_input_state");
    SYM(r_init_, "retro_init");
    SYM(r_deinit_, "retro_deinit");
    SYM(r_get_sysinfo_, "retro_get_system_info");
    SYM(r_get_avinfo_, "retro_get_system_av_info");
    SYM(r_set_port_dev_, "retro_set_controller_port_device");
    SYM(r_reset_, "retro_reset");
    SYM(r_run_, "retro_run");
    SYM(r_ser_size_, "retro_serialize_size");
    SYM(r_serialize_, "retro_serialize");
    SYM(r_unserialize_, "retro_unserialize");
    SYM(r_load_game_, "retro_load_game");
    SYM(r_unload_game_, "retro_unload_game");
#undef SYM
    r_mem_data_ = reinterpret_cast<decltype(r_mem_data_)>(dlsym(handle_, "retro_get_memory_data"));
    r_mem_size_ = reinterpret_cast<decltype(r_mem_size_)>(dlsym(handle_, "retro_get_memory_size"));
    return true;
}

static std::map<std::string, std::string> parseKv(const std::string& s) {
    std::map<std::string, std::string> m;
    std::stringstream ss(s);
    std::string line;
    while (std::getline(ss, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        m[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return m;
}

std::string Engine::errorSummary(const std::string& head) {
    // Lấy các dòng log cảnh báo/lỗi gần nhất để báo cho người dùng
    std::lock_guard<std::mutex> lk(logMu_);
    std::string out = head;
    int n = 0;
    for (auto it = log_.rbegin(); it != log_.rend() && n < 25; ++it) {
        if (it->rfind("[E]", 0) == 0 || it->rfind("[W]", 0) == 0 || it->rfind("[MSG]", 0) == 0) {
            out.insert(head.size(), "\n" + *it);
            ++n;
        }
    }
    return out;
}

std::string Engine::load(const std::string& corePath, const std::string& systemDir, const std::string& saveDir,
                         const std::string& romPath, const std::string& overrides) {
    if (handle_) stop();
    {
        std::lock_guard<std::mutex> lk(logMu_);
        log_.clear();
        msgs_.clear();
    }
    corePath_ = corePath;
    systemDir_ = systemDir;
    saveDir_ = saveDir;
    {
        std::lock_guard<std::mutex> lk(optMu_);
        overrides_ = parseKv(overrides);
        values_.clear();
        retBuf_.clear();
        opts_.clear();
        optOrder_.clear();
        descs_.clear();
    }
    ctrlPorts_ = 0;
    updateDisplay_.callback = nullptr;
    pixFmt_ = RETRO_PIXEL_FORMAT_0RGB1555;
    {
        std::lock_guard<std::mutex> lk(infoMu_);
        info_ = FrameInfo();
    }
    {
        std::lock_guard<std::mutex> lk(vidMu_);
        front_.clear();
        serial_ = 0;
    }
    rHead_ = 0;
    rTail_ = 0;
    shutdownRequested_ = false;
    framesRun_ = 0;
    for (auto& p : pad_) p.store(0);

    handle_ = dlopen(corePath.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle_) {
        // trên Android có thể nạp bằng tên thư viện trong APK
        std::string base = corePath.substr(corePath.find_last_of('/') + 1);
        handle_ = dlopen(base.c_str(), RTLD_NOW | RTLD_LOCAL);
    }
    if (!handle_) {
        const char* e = dlerror();
        return std::string("Không nạp được lõi giả lập: ") + (e ? e : corePath);
    }
    if (!resolveSymbols()) {
        std::string err = errorSummary("Lõi giả lập không hợp lệ.");
        dlclose(handle_);
        handle_ = nullptr;
        return err;
    }
    r_set_env_(&Engine::envCb);
    r_set_video_(&Engine::videoCb);
    r_set_audio_(&Engine::audioCb);
    r_set_audio_batch_(&Engine::audioBatchCb);
    r_set_input_poll_(&Engine::inputPollCb);
    r_set_input_state_(&Engine::inputStateCb);
    r_init_();
    inited_ = true;

    retro_system_info si{};
    r_get_sysinfo_(&si);
    addLog(std::string("[I] Lõi: ") + (si.library_name ? si.library_name : "?") + " " + (si.library_version ? si.library_version : ""));
    coreVersion_ = std::string(si.library_name ? si.library_name : "?") + " " + (si.library_version ? si.library_version : "");

    retro_game_info gi{};
    gi.path = romPath.c_str();
    std::vector<uint8_t> blob;
    if (!si.need_fullpath) {
        std::ifstream f(romPath, std::ios::binary);
        if (!f) { teardown(); return "Không đọc được file ROM: " + romPath; }
        blob.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        gi.data = blob.data();
        gi.size = blob.size();
    }
    if (!r_load_game_(&gi)) {
        std::string err = errorSummary("Không chạy được ROM này. Chi tiết từ lõi giả lập:");
        teardown();
        return err;
    }
    gameLoaded_ = true;

    // SRAM: <thư mục lưu>/<tên rom>.srm
    {
        std::string base = romPath.substr(romPath.find_last_of('/') + 1);
        auto dot = base.find_last_of('.');
        if (dot != std::string::npos) base = base.substr(0, dot);
        sramPath_ = saveDir_ + "/" + base + ".srm";
        loadSramFile();
    }

    retro_system_av_info av{};
    r_get_avinfo_(&av);
    applyAvInfo(av);
    for (unsigned p = 0; p < 4; ++p) r_set_port_dev_(p, RETRO_DEVICE_JOYPAD);
    return "";
}

void Engine::teardown() {
    if (handle_) {
        if (gameLoaded_) writeSramFile();
        if (gameLoaded_ && r_unload_game_) r_unload_game_();
        if (inited_ && r_deinit_) r_deinit_();
        dlclose(handle_);
    }
    handle_ = nullptr;
    gameLoaded_ = false;
    inited_ = false;
    updateDisplay_.callback = nullptr;
    r_mem_data_ = nullptr;
    r_mem_size_ = nullptr;
    sramPath_.clear();
}

void Engine::loadSramFile() {
    if (!r_mem_data_ || !r_mem_size_ || sramPath_.empty()) return;
    size_t sz = r_mem_size_(RETRO_MEMORY_SAVE_RAM);
    void* p = r_mem_data_(RETRO_MEMORY_SAVE_RAM);
    if (!sz || !p) return;
    FILE* f = fopen(sramPath_.c_str(), "rb");
    if (!f) return;
    size_t n = fread(p, 1, sz, f);
    fclose(f);
    addLog("[I] Đã nạp SRAM " + sramPath_ + " (" + std::to_string(n) + " byte)");
}

bool Engine::writeSramFile() {
    if (!r_mem_data_ || !r_mem_size_ || sramPath_.empty()) return false;
    size_t sz = r_mem_size_(RETRO_MEMORY_SAVE_RAM);
    void* p = r_mem_data_(RETRO_MEMORY_SAVE_RAM);
    if (!sz || !p) return false;
    std::string tmp = sramPath_ + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(p, 1, sz, f) == sz;
    ok = (fclose(f) == 0) && ok;
    if (!ok || rename(tmp.c_str(), sramPath_.c_str()) != 0) { remove(tmp.c_str()); return false; }
    return true;
}

bool Engine::saveSram() {
    if (!isLoaded()) return false;
    return runOnLoop([this] { return writeSramFile(); });
}

// ======================= vòng lặp =======================
bool Engine::runOnLoop(std::function<bool()> fn) {
    if (!running_.load() || std::this_thread::get_id() == th_.get_id()) return fn();
    auto st = std::make_shared<std::pair<bool, bool>>(false, false);  // done, result
    {
        std::lock_guard<std::mutex> lk(cmdMu_);
        cmds_.push_back({std::move(fn), st});
    }
    cmdCv_.notify_all();
    std::unique_lock<std::mutex> lk(doneMu_);
    doneCv_.wait(lk, [&] { return st->first || !running_.load(); });
    return st->first ? st->second : false;
}

void Engine::drainCommands() {
    std::deque<std::pair<std::function<bool()>, std::shared_ptr<std::pair<bool, bool>>>> q;
    {
        std::lock_guard<std::mutex> lk(cmdMu_);
        q.swap(cmds_);
    }
    for (auto& c : q) {
        bool r = c.first();
        {
            std::lock_guard<std::mutex> lk(doneMu_);
            c.second->second = r;
            c.second->first = true;
        }
        doneCv_.notify_all();
    }
}

void Engine::start() {
    if (!isLoaded() || running_.load()) return;
    running_ = true;
    th_ = std::thread([this] { runLoop(); });
}

void Engine::runLoop() {
    auto next = Clock::now();
    while (running_.load()) {
        drainCommands();
        if (paused_.load() || shutdownRequested_.load()) {
            std::unique_lock<std::mutex> lk(cmdMu_);
            cmdCv_.wait_for(lk, std::chrono::milliseconds(20));
            next = Clock::now();
            continue;
        }
        computeInput();
        if (netOn_.load() && !netStep()) continue;  // online: chờ phím của người khác
        if (replayOn_.load() && !replayStep()) { paused_.store(true); continue; }  // xem lại: hết trận thì dừng
        const FrameInfo fi = frameInfo();
        const int speed = replayOn_.load() ? replaySpeed_.load() : 1;
        const bool audioDriven = speed == 1 && (nowMs() - lastPullMs_.load()) < 250;
        if (audioDriven) {
            // Đồng bộ theo âm thanh: giữ bộ đệm ~3 khung hình
            const size_t target = (size_t)(fi.sampleRate / fi.fps * 3);
            int waited = 0;
            while (audioFill() > target && running_.load() && waited < 100 && !paused_.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                ++waited;
            }
            next = Clock::now();
        } else {
            const auto frameDur = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / (fi.fps * speed)));
            next += frameDur;
            auto now = Clock::now();
            if (next > now) std::this_thread::sleep_until(next);
            else if (now - next > std::chrono::milliseconds(200)) next = now;  // tụt quá xa thì bỏ qua
        }
        if (!running_.load()) break;
        // menu cài đặt máy: khởi động lại -> giữ Test ~5,5 giây lúc máy khởi động (máy nào cũng thấy Test: lúc bật hay đang chạy)
        if (int sv = service_.load(); sv > 0) {
            if (sv == SERVICE_RESET_AT) r_reset_();
            service_.store(sv >= SERVICE_RESET_AT + SERVICE_HOLD_AFTER ? 0 : sv + 1);
        }
        r_run_();
        advanceInput();
        framesRun_.fetch_add(1);
        if (netOn_.load()) {
            ++netFrame_;
            // kiểm thử đồng bộ: FBA_DUMP_FRAMES="1000,2000" => ghi trạng thái game ở đúng các khung đó
            static const char* dump = getenv("FBA_DUMP_FRAMES");
            if (dump && r_ser_size_) {
                for (auto& t : [&] { std::vector<uint32_t> v; std::stringstream ss(dump); std::string x; while (std::getline(ss, x, ',')) v.push_back((uint32_t)atoi(x.c_str())); return v; }())
                    if (t == netFrame_) {
                        std::vector<uint8_t> st(r_ser_size_());
                        if (r_serialize_(st.data(), st.size())) {
                            std::string fn = std::string(getenv("FBA_DUMP_PREFIX") ? getenv("FBA_DUMP_PREFIX") : "dump") + "_" + std::to_string(t) + ".state";
                            if (FILE* f = fopen(fn.c_str(), "wb")) { fwrite(st.data(), 1, st.size(), f); fclose(f); }
                            std::lock_guard<std::mutex> vl(vidMu_);
                            if (FILE* f = fopen((fn + ".raw").c_str(), "wb")) { fwrite(&fw_, 4, 1, f); fwrite(&fh_, 4, 1, f); fwrite(front_.data(), 4, front_.size(), f); fclose(f); }
                        }
                    }
            }
        }
        else if (replayOn_.load()) { ++netFrame_; repPos_.fetch_add(1); }
    }
    drainCommands();
    netOn_ = false;
    std::lock_guard<std::mutex> lk(netMu_);
    net_.reset();
}

// ======================= auto click + macro =======================
void Engine::computeInput() {
    const int half = turboHalf_.load();
    std::lock_guard<std::mutex> lk(macroMu_);
    for (int p = 0; p < 4; ++p) {
        uint32_t m = pad_[p].load(std::memory_order_relaxed);
        const uint32_t t = turbo_[p].load(std::memory_order_relaxed) & m;
        // pha 1 (bấm) rồi pha 2 (nhả), mỗi pha `half` khung; bắt đầu luôn bằng pha bấm
        if (t && ((turboCount_[p] / (uint32_t)half) & 1)) m &= ~t;
        if (!macro_[p].empty()) m |= macro_[p].front();
        eff_[p] = m;
    }
}

void Engine::advanceInput() {
    std::lock_guard<std::mutex> lk(macroMu_);
    for (int p = 0; p < 4; ++p) {
        if (turbo_[p].load(std::memory_order_relaxed) & pad_[p].load(std::memory_order_relaxed)) ++turboCount_[p];
        else turboCount_[p] = 0;
        if (!macro_[p].empty()) macro_[p].pop_front();
    }
}

// ======================= chơi online =======================
bool Engine::netStep() {
    Netplay* n = net_.get();
    if (!n) { netOn_ = false; return true; }
    std::vector<uint8_t> st;
    uint32_t f;
    if (n->takeState(st, f)) {
        if (!r_unserialize_(st.data(), st.size())) addLog("[E] Online: không nạp được trạng thái từ người chơi");
        netFrame_ = f;
        std::string so;
        if (n->takeStateOptions(so)) applyNetOptions(so, false);
        addLog("[I] Online: đã đồng bộ tại khung " + std::to_string(f));
    }
    if (n->waitingState()) { n->waitData(10); return false; }
    // máy chủ xin trạng thái game cho người mới vào (chơi hoặc xem)
    for (int req = n->takeStateRequest(); req != -2; req = n->takeStateRequest()) {
        size_t sz = r_ser_size_();
        std::vector<uint8_t> buf(sz);
        n->resendOptions(netFrame_);   // cheat / DIP không nằm trong trạng thái game
        if (sz && r_serialize_(buf.data(), sz)) n->sendState(netFrame_, buf);
        if (req >= 0) n->addPlayer(req);  // chủ phòng: người mới thành PL2/PL3… từ khung chưa gửi phím
    }
    uint32_t m[4];
    if (!n->step(netFrame_, eff_[0], m)) { n->waitData(4); return false; }
    std::string fo;
    if (n->takeFrameOptions(fo)) applyNetOptions(fo, true);   // trước khi gán phím: "@pmap" đổi vị trí có hiệu lực ngay khung này
    // kênh mạng c (slot trên máy chủ) điều khiển nhân vật pmap_[c] (đổi PL1..PL4 giữa trận)
    uint32_t o[4] = {0, 0, 0, 0};
    for (int c = 0; c < 4; ++c) o[pmap_[c] & 3] |= m[c];
    for (int i = 0; i < 4; ++i) netPad_[i] = o[i];
    return true;
}

// Bộ tuỳ chọn của chủ phòng: mỗi dòng "key=value"; dòng "@reset=1" = khởi động lại game (áp dụng DIP).
// Gọi trên luồng giả lập ngay trước retro_run của khung => mọi máy đổi ở cùng một khung.
void Engine::applyNetOptions(const std::string& text, bool allowReset) {
    bool reset = false;
    int n = 0;
    {
        std::lock_guard<std::mutex> lk(optMu_);
        size_t pos = 0;
        while (pos < text.size()) {
            size_t e = text.find('\n', pos);
            if (e == std::string::npos) e = text.size();
            std::string line = text.substr(pos, e - pos);
            pos = e + 1;
            size_t eq = line.find('=');
            if (eq == std::string::npos || eq == 0) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            if (k == "@reset") { reset = v == "1"; continue; }
            if (k == "@pmap") {   // "@pmap=0123": kênh c điều khiển PL(v[c]+1) — phải là hoán vị 0..3
                if (v.size() == 4) {
                    uint8_t p[4]; int seen = 0;
                    for (int c = 0; c < 4; ++c) { p[c] = (uint8_t)(v[c] - '0'); if (p[c] < 4) seen |= 1 << p[c]; }
                    if (seen == 15) for (int c = 0; c < 4; ++c) pmap_[c] = p[c];
                }
                continue;
            }
            // chủ phòng mở menu cài đặt máy (F2): mọi máy cùng khởi động lại + giữ Test từ khung này
            if (k == "@service") { if (v == "1" && allowReset) service_.store(1); continue; }
            if (opts_.find(k) == opts_.end()) continue;   // chỉ nhận tuỳ chọn mà lõi có
            values_[k] = v;
            ++n;
        }
    }
    if (n) varUpdated_.store(true);
    if (reset && allowReset) r_reset_();
    addLog("[I] Online: áp dụng " + std::to_string(n) + " tuỳ chọn DIP của chủ phòng tại khung " +
           std::to_string(netFrame_) + (reset && allowReset ? " (khởi động lại)" : ""));
}

void Engine::netOptions(const std::string& text) {
    runOnLoop([this, text] {
        std::lock_guard<std::mutex> lk(netMu_);
        if (net_) net_->sendOptions(text);
        return true;
    });
}

bool Engine::netStart(int fd, int slot, int active, int delay, bool needState, int udpPort, uint32_t token) {
    if (!isLoaded()) return false;
    return runOnLoop([=] {
        {
            std::lock_guard<std::mutex> lk(netMu_);
            net_.reset(new Netplay(fd, slot, (uint8_t)active, delay, needState, udpPort, token));
        }
        netFrame_ = 0;
        for (auto& p : netPad_) p = 0;
        for (int c = 0; c < 4; ++c) pmap_[c] = (uint8_t)c;
        if (!needState) r_reset_();  // mọi máy bắt đầu từ cùng trạng thái
        netOn_ = true;
        addLog("[I] Online: slot " + std::to_string(slot) + ", độ trễ " + std::to_string(delay) + " khung, UDP " +
               (udpPort > 0 ? std::to_string(udpPort) : std::string("tắt")));
        return true;
    });
}

bool Engine::netPoll(std::vector<uint8_t>& out) {
    std::lock_guard<std::mutex> lk(netMu_);
    return net_ && net_->popMsg(out);
}

void Engine::netSend(int type, const std::vector<uint8_t>& data) {
    std::lock_guard<std::mutex> lk(netMu_);
    if (net_) net_->sendRaw((uint8_t)type, data.data(), data.size());
}

void Engine::netStop() {
    runOnLoop([this] { netOn_ = false; std::lock_guard<std::mutex> lk(netMu_); net_.reset(); return true; });
}

std::string Engine::netStatus() {
    std::lock_guard<std::mutex> lk(netMu_);
    if (!netOn_.load() || !net_) return "off";
    Netplay* n = net_.get();
    if (n->waitingState()) return "wait-state";
    return "play:" + std::to_string(n->slot()) + ":" + std::to_string(n->stalls()) + ":" +
           std::to_string(n->leftMask()) + ":" + (n->closed() ? "1" : "0") + ":" + (n->udpOk() ? "1" : "0") + ":" + std::to_string(n->pingMs());
}

void Engine::stop() {
    if (running_.exchange(false)) {
        cmdCv_.notify_all();
        doneCv_.notify_all();
        if (th_.joinable()) th_.join();
    } else if (th_.joinable()) {
        th_.join();
    }
    teardown();
}

// ======================= tiện ích =======================
bool Engine::reset() {
    if (!isLoaded()) return false;
    return runOnLoop([this] { r_reset_(); return true; });
}

bool Engine::serviceMenu() {
    // online: chủ phòng gửi "@service=1" qua gói DIP (applyNetOptions) để cả phòng cùng vào
    if (!isLoaded() || netOn_.load() || replayOn_.load()) return false;
    return runOnLoop([this] {
        // bảo đảm lõi dùng tổ hợp "giữ Start" làm nút Test
        {
            std::lock_guard<std::mutex> lk(optMu_);
            auto it = values_.find("fbneo-diagnostic-input");
            if (it != values_.end() && it->second != "Hold Start") { it->second = "Hold Start"; varUpdated_.store(true); }
        }
        service_.store(1);
        return true;
    });
}

bool Engine::saveState(const std::string& path) {
    if (!isLoaded()) return false;
    return runOnLoop([this, path] {
        size_t sz = r_ser_size_();
        if (!sz) { addLog("[E] Game này không hỗ trợ lưu trạng thái"); return false; }
        std::vector<uint8_t> buf(sz);
        if (!r_serialize_(buf.data(), sz)) { addLog("[E] Lưu trạng thái thất bại"); return false; }
        std::string tmp = path + ".tmp";
        FILE* f = fopen(tmp.c_str(), "wb");
        if (!f) { addLog("[E] Không ghi được " + path); return false; }
        bool ok = fwrite(buf.data(), 1, sz, f) == sz;
        ok = (fclose(f) == 0) && ok;
        if (!ok || rename(tmp.c_str(), path.c_str()) != 0) { remove(tmp.c_str()); return false; }
        return true;
    });
}

bool Engine::loadState(const std::string& path) {
    if (!isLoaded()) return false;
    return runOnLoop([this, path] {
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) return false;
        std::vector<uint8_t> buf;
        uint8_t tmp[65536];
        size_t n;
        while ((n = fread(tmp, 1, sizeof(tmp), f)) > 0) buf.insert(buf.end(), tmp, tmp + n);
        fclose(f);
        if (buf.empty()) return false;
        bool ok = r_unserialize_(buf.data(), buf.size());
        if (!ok) addLog("[E] Bản lưu không khớp với game/phiên bản lõi");
        return ok;
    });
}

// ======================= xem lại trận =======================
bool Engine::replayStart(const std::vector<uint8_t>& state, uint32_t startFrame, std::vector<uint32_t>&& pads,
                         std::map<uint32_t, std::string>&& opts) {
    auto padsP = std::make_shared<std::vector<uint32_t>>(std::move(pads));
    auto optsP = std::make_shared<std::map<uint32_t, std::string>>(std::move(opts));
    return runOnLoop([this, &state, startFrame, padsP, optsP] {
        if (!r_unserialize_ || !r_unserialize_(state.data(), state.size())) {
            addLog("[E] Xem lại: không nạp được trạng thái đầu trận (khác bản ROM / lõi?)");
            return false;
        }
        repPads_.swap(*padsP);
        repOpts_.swap(*optsP);
        repTotal_ = (uint32_t)(repPads_.size() / 4);
        netFrame_ = startFrame;
        for (int c = 0; c < 4; ++c) pmap_[c] = (uint8_t)c;
        // DIP đang dùng lúc bắt đầu (bộ mới nhất có khung <= khung bắt đầu)
        auto it = repOpts_.upper_bound(startFrame);
        if (it != repOpts_.begin()) applyNetOptions(std::prev(it)->second, false);
        repPos_.store(0);
        replayDone_.store(false);
        replayOn_.store(true);
        addLog("[I] Xem lại: " + std::to_string(repTotal_) + " khung từ khung " + std::to_string(startFrame));
        return true;
    });
}

void Engine::replayStop() {
    runOnLoop([this] { replayOn_.store(false); repPads_.clear(); repOpts_.clear(); repTotal_ = 0; return true; });
}

bool Engine::replayStep() {
    const uint32_t pos = repPos_.load();
    if (pos >= repTotal_) { replayDone_.store(true); return false; }
    if (pos > 0) {   // khung bắt đầu đã áp dụng ở replayStart
        auto it = repOpts_.find(netFrame_);
        if (it != repOpts_.end()) applyNetOptions(it->second, true);
    }
    uint32_t o[4] = {0, 0, 0, 0};
    for (int c = 0; c < 4; ++c) o[pmap_[c] & 3] |= repPads_[(size_t)pos * 4 + c];
    for (int i = 0; i < 4; ++i) netPad_[i] = o[i];
    return true;
}

std::string Engine::replayStatus() {
    return std::to_string(repPos_.load()) + ":" + std::to_string(repTotal_) + ":" + (replayDone_.load() ? "1" : "0");
}

int Engine::replayExportFrame(uint8_t* yuv, int W, int H, int16_t* audio, int maxAudio) {
    int result = -1;
    runOnLoop([&] {
        if (!replayOn_.load() || !replayStep()) return true;
        r_run_();
        ++netFrame_;
        repPos_.fetch_add(1);
        framesRun_.fetch_add(1);
        // ảnh: thu/phóng (lấy điểm gần nhất) về W×H, đổi sang YUV 4:2:0 (I420)
        {
            std::lock_guard<std::mutex> lk(vidMu_);
            const int sw = fw_, sh = fh_;
            uint8_t* Y = yuv;
            uint8_t* U = yuv + W * H;
            uint8_t* V = U + (W / 2) * (H / 2);
            if (sw > 0 && sh > 0 && !front_.empty()) {
                std::vector<int> xs(W);
                for (int x = 0; x < W; ++x) xs[x] = (int)((int64_t)x * sw / W);
                for (int y = 0; y < H; ++y) {
                    const uint32_t* row = front_.data() + (size_t)((int64_t)y * sh / H) * sw;
                    uint8_t* yr = Y + (size_t)y * W;
                    for (int x = 0; x < W; ++x) {
                        uint32_t p = row[xs[x]];
                        int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
                        yr[x] = (uint8_t)(((66 * r + 129 * g + 25 * b + 128) >> 8) + 16);
                    }
                    if ((y & 1) == 0) {
                        uint8_t* ur = U + (size_t)(y / 2) * (W / 2);
                        uint8_t* vr = V + (size_t)(y / 2) * (W / 2);
                        for (int x = 0; x < W; x += 2) {
                            uint32_t p = row[xs[x]];
                            int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
                            ur[x / 2] = (uint8_t)(((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128);
                            vr[x / 2] = (uint8_t)(((112 * r - 94 * g - 18 * b + 128) >> 8) + 128);
                        }
                    }
                }
            } else {
                memset(Y, 16, (size_t)W * H);
                memset(U, 128, (size_t)(W / 2) * (H / 2) * 2);
            }
        }
        // tiếng: lấy hết phần khung vừa chạy tạo ra (không tắt tiếng dù vòng lặp đang dừng)
        size_t head = rHead_.load(std::memory_order_acquire);
        size_t tail = rTail_.load(std::memory_order_relaxed);
        size_t n = head - tail;
        if (n > (size_t)maxAudio) n = (size_t)maxAudio;
        for (size_t i = 0; i < n; ++i) {
            size_t idx = ((tail + i) & (kRing - 1)) * 2;
            audio[i * 2] = ring_[idx];
            audio[i * 2 + 1] = ring_[idx + 1];
        }
        rTail_.store(head, std::memory_order_release);
        result = (int)n;
        return true;
    });
    return result;
}
