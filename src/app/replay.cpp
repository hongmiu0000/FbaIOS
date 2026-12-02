#include "replay.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <ctime>
#include <fstream>
#include <set>

#include "http.h"
#include "json.h"
#include "romcloud.h"
#include "util.h"

namespace fba {

// ---------------------------------------------------------------- AES-128 (chỉ mã hoá khối, đủ cho CTR)
namespace {
const uint8_t SBOX[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16};

struct Aes128 {
    uint8_t rk[176];
    explicit Aes128(const uint8_t key[16]) {
        static const uint8_t RCON[10] = {0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1b, 0x36};
        memcpy(rk, key, 16);
        for (int i = 4; i < 44; ++i) {
            uint8_t t[4] = {rk[(i - 1) * 4], rk[(i - 1) * 4 + 1], rk[(i - 1) * 4 + 2], rk[(i - 1) * 4 + 3]};
            if (i % 4 == 0) {
                uint8_t x = t[0];
                t[0] = SBOX[t[1]] ^ RCON[i / 4 - 1]; t[1] = SBOX[t[2]]; t[2] = SBOX[t[3]]; t[3] = SBOX[x];
            }
            for (int k = 0; k < 4; ++k) rk[i * 4 + k] = rk[(i - 4) * 4 + k] ^ t[k];
        }
    }
    static uint8_t xt(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }
    void encrypt(const uint8_t in[16], uint8_t out[16]) const {
        uint8_t s[16];
        for (int i = 0; i < 16; ++i) s[i] = in[i] ^ rk[i];
        for (int r = 1; r <= 10; ++r) {
            uint8_t t[16];
            for (int i = 0; i < 16; ++i) t[i] = SBOX[s[i]];
            // ShiftRows (cột-major: s[c*4 + r])
            for (int c = 0; c < 4; ++c)
                for (int row = 0; row < 4; ++row) s[c * 4 + row] = t[((c + row) % 4) * 4 + row];
            if (r < 10) {
                for (int c = 0; c < 4; ++c) {
                    uint8_t* a = s + c * 4;
                    uint8_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3], all = a0 ^ a1 ^ a2 ^ a3;
                    a[0] ^= all ^ xt(a0 ^ a1); a[1] ^= all ^ xt(a1 ^ a2); a[2] ^= all ^ xt(a2 ^ a3); a[3] ^= all ^ xt(a3 ^ a0);
                }
            }
            for (int i = 0; i < 16; ++i) s[i] ^= rk[r * 16 + i];
        }
        memcpy(out, s, 16);
    }
};

void aesCtr(const uint8_t key[16], const uint8_t iv[16], const uint8_t* in, size_t n, std::string& out) {
    Aes128 aes(key);
    uint8_t ctr[16], ks[16];
    memcpy(ctr, iv, 16);
    out.resize(n);
    for (size_t i = 0; i < n; i += 16) {
        aes.encrypt(ctr, ks);
        for (size_t k = 0; k < 16 && i + k < n; ++k) out[i + k] = (char)(in[i + k] ^ ks[k]);
        for (int k = 15; k >= 0; --k) if (++ctr[k]) break;   // bộ đếm 128 bit big-endian (giống Java CTR)
    }
}

struct BE {
    const std::string& s; size_t p = 0;
    explicit BE(const std::string& x) : s(x) {}
    bool ok(size_t n) const { return p + n <= s.size(); }
    uint32_t u32() { if (!ok(4)) { p = s.size(); return 0; } uint32_t v = ((uint8_t)s[p] << 24) | ((uint8_t)s[p + 1] << 16) | ((uint8_t)s[p + 2] << 8) | (uint8_t)s[p + 3]; p += 4; return v; }
    bool bytes(std::string& out) { uint32_t n = u32(); if (!ok(n)) return false; out = s.substr(p, n); p += n; return true; }
};
uint32_t le32(const uint8_t* b) { return b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24); }
}  // namespace

std::string ReplayData::versus() const {
    std::string s;
    for (auto& p : players) { if (!s.empty()) s += " VS "; s += p.name; }
    return s;
}

bool replayParse(const std::string& raw, ReplayData& d, std::string& err) {
    if (raw.size() < 20 || raw.compare(0, 4, "FBR1") != 0) { err = "Không phải file trận đấu FBA Online"; return false; }
    static const uint8_t KEY[16] = {'F', 'B', 'A', '-', 'O', 'n', 'l', 'i', 'n', 'e', '-', 'R', 'p', 'l', '-', '1'};
    std::string z;
    aesCtr(KEY, (const uint8_t*)raw.data() + 4, (const uint8_t*)raw.data() + 20, raw.size() - 20, z);
    std::string body;
    if (!zlibInflate(z, body)) { err = "File trận hỏng (không giải nén được)"; return false; }
    BE r(body);
    std::string headTxt, state;
    if (!r.bytes(headTxt)) { err = "File trận hỏng"; return false; }
    Json head = Json::parse(headTxt);
    d.startFrame = r.u32();
    if (!r.bytes(state)) { err = "File trận hỏng"; return false; }
    d.state.assign(state.begin(), state.end());
    uint32_t nOpt = r.u32();
    for (uint32_t i = 0; i < nOpt && r.ok(4); ++i) {
        std::string p;
        if (!r.bytes(p)) break;
        if (p.size() >= 4) d.opts[le32((const uint8_t*)p.data())] = p.substr(4);
    }
    uint32_t n = r.u32();
    if (!r.ok((size_t)n * 9)) n = (uint32_t)((body.size() - r.p) / 9);
    const uint8_t* inp = (const uint8_t*)body.data() + r.p;
    std::map<uint32_t, std::array<uint32_t, 4>> masks;
    std::map<uint32_t, int> have;
    int64_t last = (int64_t)d.startFrame - 1;
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t* o = inp + (size_t)i * 9;
        uint32_t fr = le32(o); int s = o[4] & 3; uint32_t m = le32(o + 5);
        if (fr < d.startFrame) continue;
        auto& mm = masks[fr];
        if (have.find(fr) == have.end()) mm = {0, 0, 0, 0};
        mm[s] = m;
        have[fr] |= 1 << s;
        if ((int64_t)fr > last) last = fr;
    }
    int delay = (int)head["delay"].num(3);
    d.pads.clear();
    for (int64_t fr = d.startFrame; fr <= last; ++fr) {
        auto h = have.find((uint32_t)fr);
        int hv = h == have.end() ? 0 : h->second;
        if (!(hv & 1)) {
            if (fr < delay) { for (int k = 0; k < 4; ++k) d.pads.push_back(0); continue; }
            break;   // thiếu phím chủ phòng: hết dữ liệu
        }
        auto& m = masks[(uint32_t)fr];
        uint32_t need = ((m[0] >> 28) & 0xF) | 1;
        for (int p = 0; p < 4; ++p) d.pads.push_back(((need & (1u << p)) && (hv & (1 << p))) ? (m[p] & 0x07FFFFFF) : 0);
    }
    auto& pl = head["players"];
    for (size_t i = 0; i < pl.size(); ++i) {
        std::string nm = pl[i]["name"].str();
        if (!nm.empty()) d.players.push_back({(int)i, nm, pl[i]["uid"].str(), pl[i]["avatar"].str()});
    }
    d.game = head["game"].str(); d.title = head["title"].str(); d.dat = head["dat"].str(); d.fingerprint = head["fp"].str();
    d.date = head["date"].i64(); d.ms = head["ms"].i64();
    if (d.game.empty()) { err = "File trận thiếu tên game"; return false; }
    return true;
}

std::string replayClock(long long s) {
    char b[32];
    if (s >= 3600) snprintf(b, sizeof b, "%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60);
    else snprintf(b, sizeof b, "%lld:%02lld", s / 60, s % 60);
    return b;
}

std::string replayDate(long long ms) {
    time_t t = (time_t)(ms / 1000);
    tm lt{};
#ifdef _WIN32
    localtime_s(&lt, &t);
#else
    localtime_r(&t, &lt);
#endif
    char b[40];
    strftime(b, sizeof b, "%d/%m/%Y %H:%M", &lt);
    return b;
}

ReplayCloud::~ReplayCloud() {
    if (th_.joinable()) th_.join();
    if (fth_.joinable()) fth_.join();
}

void ReplayCloud::list(const std::string& q, const std::string& uid, int from) {
    if (loading_.exchange(true)) return;
    if (th_.joinable()) th_.join();
    if (from == 0) { std::lock_guard<std::mutex> lk(mu_); items_.clear(); total_ = 0; }
    th_ = std::thread([this, q, uid, from] {
        const char* cfg = getenv("FBA_CONFIG_URL") ? getenv("FBA_CONFIG_URL") : CONFIG_URL;
        std::string url = std::string(cfg) + (strchr(cfg, '?') ? "&" : "?") + "action=replays&q=" + urlEncode(q) + "&uid=" + urlEncode(uid) +
                          "&from=" + std::to_string(from) + "&t=" + std::to_string((long long)time(nullptr));
        std::string body, err;
        std::vector<ReplayItem> out;
        int total = 0;
        if (httpGet(url, body, err)) {
            Json j = Json::parse(body);
            if (j.type != Json::OBJ) err = "Máy chủ trả về dữ liệu lạ";
            total = (int)j["total"].num();
            auto& a = j["list"];
            for (size_t i = 0; i < a.size(); ++i) {
                auto& o = a[i];
                ReplayItem it;
                it.id = o["id"].str(); it.date = o["date"].i64(); it.game = o["game"].str(); it.title = o["title"].str();
                it.ms = o["ms"].i64(); it.frames = (int)o["frames"].num(); it.size = o["size"].i64();
                auto& pa = o["players"];
                for (size_t k = 0; k < pa.size(); ++k)
                    it.players.push_back({(int)pa[k]["slot"].num((double)k), pa[k]["name"].str(), pa[k]["uid"].str(), pa[k]["avatar"].str()});
                if (!it.id.empty()) out.push_back(it);
            }
        }
        std::lock_guard<std::mutex> lk(mu_);
        err_ = err;
        if (err.empty()) { items_.insert(items_.end(), out.begin(), out.end()); total_ = total; }
        loadedOnce_ = true;
        loading_ = false;
    });
}

void ReplayCloud::fetch(const std::string& dir, const ReplayItem& it) {
    if (fetching_.exchange(true)) return;
    if (fth_.joinable()) fth_.join();
    std::string id = it.id;
    fth_ = std::thread([this, dir, id] {
        makeDirs(dir);
        std::string safe;
        for (char c : id) if (isalnum((unsigned char)c) || c == '_' || c == '-') safe += c;
        std::string f = joinPath(dir, safe + ".fbr"), err;
        bool ok = false;
        std::string have = readFile(f);
        if (have.size() > 20) ok = true;
        else {
            std::string part = f + ".part", ct;
            std::atomic<bool> cancel{false};
            if (httpDownload(driveDirectUrl(id), part, [](uint64_t, uint64_t) {}, cancel, err, ct)) {
                std::string raw = readFile(part);
                ReplayData d;
                if (lower(ct).find("text/html") != std::string::npos) err = "Drive từ chối tải file trận";
                else if (replayParse(raw, d, err)) { writeFile(f, raw); ok = true; }
            }
            removeTree(part);
            // giữ tối đa 30 trận đã tải
            std::vector<std::string> fs;
            for (auto& n : listDir(dir)) if (endsWithI(n, ".fbr")) fs.push_back(n);
            if (fs.size() > 30) {
                std::sort(fs.begin(), fs.end(), [&](const std::string& a, const std::string& b) { return fileMtime(joinPath(dir, a)) > fileMtime(joinPath(dir, b)); });
                for (size_t i = 30; i < fs.size(); ++i) removeTree(joinPath(dir, fs[i]));
            }
        }
        std::lock_guard<std::mutex> lk(mu_);
        fetchedPath_ = ok ? f : "";
        fetchErr_ = ok ? "" : (err.empty() ? "Không tải được trận đấu" : err);
        fetchedReady_ = true;
        fetching_ = false;
    });
}

bool ReplayCloud::takeFetched(std::string& path, std::string& err) {
    if (!fetchedReady_.exchange(false)) return false;
    std::lock_guard<std::mutex> lk(mu_);
    path = fetchedPath_; err = fetchErr_;
    return true;
}

bool isFightingGame(const std::string& dataDir, const std::string& set, const std::string& parent) {
    static std::set<std::string> s;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        for (auto& l : split(readFile(joinPath(dataDir, "fighting.txt")), '\n')) { std::string t = lower(trim(l)); if (!t.empty()) s.insert(t); }
    }
    return s.count(lower(set)) || (!parent.empty() && s.count(lower(parent)));
}

}  // namespace fba
