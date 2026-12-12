#include "romcloud.h"
#include "gamedb.h"
#include "http.h"
#include "util.h"
#include "rommatch.h"
#include "../core/plat.h"

#include <cstdio>

#include <chrono>
#include <cstdlib>
#include <string>

namespace fba {

// Máy chủ cấu hình (Apps Script) — KHÔNG để trần trong code. Chuỗi bị XOR, chỉ giải mã trong bộ nhớ lúc chạy
// (giống Updater.kt bên Android: grep / "strings" trên file exe không ra đường dẫn máy chủ).
// Đổi link: chạy tools/encode_url.py với URL mới rồi dán lại cả hai mảng K và E (cùng công thức với Android).
namespace {
const unsigned char kCfgK[] = {0x92,0x27,0x68,0xdd,0x01,0xe5,0x6c,0x83,0xc9,0xc8,0xee,0xaf};
const unsigned char kCfgE[] = {0xc1,0x09,0x65,0x35,0xc5,0x09,0xb6,0xb8,0x89,0xf9,0xed,0x56,0x4d,0x9d,0xab,0xb6,0x45,0xc0,0x62,0x67,0x0b,0x20,0x68,0xc4,0xdc,0x4a,0x64,0x3c,0xfd,0x29,0xde,0x0c,0xfd,0x81,0x98,0x96,0x4e,0xf7,0xc4,0x4a,0x70,0xaf,0x7c,0xa7,0x33,0x09,0x79,0x17,0xaf,0x5b,0x74,0xf7,0xb6,0x21,0xf8,0x1d,0xb9,0xd3,0xfe,0x9b,0xb8,0xdd,0xbb,0x4e,0x82,0xb6,0x33,0xbe,0xcb,0x6a,0x28,0x36,0x05,0x5d,0x37,0xdf,0x20,0x53,0xab,0x27,0x4b,0x8b,0xa4,0x97,0x92,0xd7,0x9e,0x63,0x90,0xdf,0x34,0xba,0xd1,0xc6,0x15,0x7e,0x3a,0xbe,0x25,0xba,0x25,0xca,0x93,0x44,0x45,0x48,0x88,0xe8,0x9c,0x66,0x80,0x09,0xaf,0x6c};
std::string decodeConfigUrl() {
    std::string u;
    u.reserve(sizeof kCfgE);
    for (size_t i = 0; i < sizeof kCfgE; ++i)
        u.push_back((char)((kCfgE[i] ^ kCfgK[i % sizeof kCfgK] ^ ((i * 0x1F + 0x3B) & 0xFF)) & 0xFF));
    return u;
}
const std::string g_configUrl = decodeConfigUrl();
}  // namespace
const char* CONFIG_URL = g_configUrl.c_str();

static std::string biosOf(const GameMeta* m) {
    if (!m) return "";
    std::string hw = lower(m->hardware);
    if (hw.find("neo geo cd") != std::string::npos) return "neocdz";
    if (hw.find("neo geo") != std::string::npos) return "neogeo";
    if (hw.find("polygame master") != std::string::npos) return "pgm";
    if (hw.find("deco cassette") != std::string::npos) return "decocass";
    if (hw.find("isg selection") != std::string::npos) return "isgsm";
    if (hw.find("nmk004") != std::string::npos) return "nmk004";
    if (hw.find("ym2608") != std::string::npos) return "ym2608";
    return "";
}

std::vector<std::string> neededZips(const GameDb& db, const std::string& set) {
    std::vector<std::string> out{set};
    const GameMeta* m = db.get(set);
    if (m && !m->parent.empty()) {
        out.push_back(m->parent);
        if (const GameMeta* p = db.get(m->parent); p && !p->parent.empty()) out.push_back(p->parent);
    }
    std::string b = biosOf(m);
    if (b.empty() && m && !m->parent.empty()) b = biosOf(db.get(m->parent));
    if (!b.empty()) out.push_back(b);
    return out;
}

// Tên file tải về: nếu người dùng gõ sẵn đuôi NES (vd "Contra.nes") thì giữ nguyên, còn lại thêm ".zip" (arcade).
static bool isNesName(const std::string& g) {
    for (auto* e : {".nes", ".fds", ".unf", ".unif"}) if (endsWithI(g, e)) return true;
    return false;
}
static std::string targetFile(const std::string& g) { return isNesName(g) ? g : g + ".zip"; }

static bool haveZip(const std::string& dir, const std::string& g) {
    if (fileExists(joinPath(dir, g + ".zip"))) return true;
    for (auto& n : listDir(dir)) if (lower(n) == lower(g + ".zip")) return true;
    return false;
}

std::vector<std::string> missingZips(const GameDb& db, const std::string& dir, const std::string& set) {
    std::vector<std::string> out;
    for (auto& g : neededZips(db, set)) if (!haveZip(dir, g)) out.push_back(g);
    return out;
}

void RomFetcher::start(const std::string& dir, const std::vector<std::string>& games, bool force) {
    cancel();
    cancel_ = false; finished_ = false; ok_ = false; running_ = true;
    done_ = 0; total_ = 0; idx_ = 0; cnt_ = (int)games.size();
    th_ = std::thread([=] { run(dir, games, force); });
}

void RomFetcher::cancel() {
    cancel_ = true;
    if (th_.joinable()) th_.join();
    running_ = false;
}

bool RomFetcher::takeResult(bool& ok, std::string& err) {
    if (!finished_.exchange(false)) return false;
    ok = ok_.load();
    std::lock_guard<std::mutex> lk(mu_);
    err = err_;
    return true;
}

/**
 * Sau khi tải <game>.zip: hỏi thêm <game>.dat (RomData, cùng chỗ với ROM trên Drive — giống RomCloud.fetchDat bên Android).
 * Có => ghi đè <thư mục ROM>/romdata/<game>.dat, xoá bản trùng tên ở .romdata/ và romdata_auto cũ (trừ driver người dùng đã khoá).
 * ROM hack (vd kovplusdoraemon) cần file này mới chạy đúng driver; thiếu thì tự nhận dạng có thể sai => văng.
 */
static void fetchDat(const std::string& dir, const std::string& g, const char* cfgUrl) {
    std::string body, err, ct;
    auto t = std::chrono::system_clock::now().time_since_epoch().count();
    if (!httpGet(std::string(cfgUrl) + "?action=rom&name=" + urlEncode(g + ".dat") + "&t=" + std::to_string(t), body, err)) return;
    if (jsonValue(body, "found") != "true" || jsonValue(body, "id").empty()) return;
    if (!endsWithI(jsonValue(body, "name"), ".dat")) return;   // Apps Script cũ: chỉ biết .zip
    std::string rd = joinPath(dir, "romdata");
    makeDirs(rd);
    std::string part = joinPath(rd, "." + g + ".dat.part");
    std::atomic<bool> no{false};
    bool ok = httpDownload(driveDirectUrl(jsonValue(body, "id")), part, [](uint64_t, uint64_t) {}, no, err, ct);
    std::string text = ok ? readFile(part) : "";
    removeTree(part);
    if (!ok || text.empty() || text.size() > (8u << 20) || lower(ct).find("text/html") != std::string::npos) return;
    for (auto* d : {".romdata", "romdata"}) {
        std::string p = joinPath(dir, d);
        for (auto& n : listDir(p)) if (lower(n) == lower(g + ".dat")) removeTree(joinPath(p, n));
    }
    writeFile(joinPath(rd, g + ".dat"), text);
    if (RomMatch::pinnedDriver(dir, g).empty()) removeTree(joinPath(joinPath(dir, "romdata_auto"), g + ".dat"));   // RomData tự tạo cũ không còn đúng
}

void RomFetcher::run(std::string dir, std::vector<std::string> games, bool force) {
    std::string err;
    bool ok = true;
    makeDirs(dir);
    for (size_t i = 0; i < games.size() && ok; ++i) {
        const std::string& g = games[i];
        idx_ = (int)i; done_ = 0; total_ = 0;
        { std::lock_guard<std::mutex> lk(mu_); cur_ = g; }
        std::string fname = targetFile(g);                 // <game>.zip hoặc <game>.nes
        bool nes = isNesName(g);
        if (!force && (nes ? fileExists(joinPath(dir, fname)) : haveZip(dir, g))) continue;
        // 1) hỏi Apps Script id file trên Drive
        std::string body;
        auto t = std::chrono::system_clock::now().time_since_epoch().count();
        const char* cfgUrl = getenv("FBA_CONFIG_URL") ? getenv("FBA_CONFIG_URL") : CONFIG_URL;   // thử nghiệm
        if (!httpGet(std::string(cfgUrl) + "?action=rom&name=" + urlEncode(fname) + "&t=" + std::to_string(t), body, err)) {
            err = "Không hỏi được thư mục ROM trên Drive: " + err; ok = false; break;
        }
        if (jsonValue(body, "found") != "true" || jsonValue(body, "id").empty()) {
            err = "Thư mục ROM trên Drive chưa có " + fname + ".\nHãy tải ROM này bằng cách khác rồi chép vào thư mục game.";
            ok = false; break;
        }
        total_ = (uint64_t)atoll(jsonValue(body, "size").c_str());
        // 2) tải file
        std::string part = joinPath(dir, "." + fname + ".part"), ct;
        bool dl = httpDownload(driveDirectUrl(jsonValue(body, "id")), part,
                               [&](uint64_t d, uint64_t tot) { done_ = d; if (tot) total_ = tot; }, cancel_, err, ct);
        if (dl) {
            std::string head = readHead(part, 4);
            bool bad = lower(ct).find("text/html") != std::string::npos;
            if (!nes && head.substr(0, 2) != "PK") bad = true;       // zip phải bắt đầu "PK"
            if (nes && endsWithI(fname, ".nes") && head.substr(0, 4) != "NES\x1a") bad = true;   // .nes phải có header NES
            if (bad) { dl = false; err = "Drive từ chối tải " + fname + " (file chưa chia sẻ công khai, hoặc đã hết lượt tải trong ngày)."; }
        }
        if (!dl) { removeTree(part); ok = false; break; }
        // ghi đè bản cũ (kể cả khác hoa / thường)
        for (auto& n : listDir(dir)) if (lower(n) == lower(fname)) removeTree(joinPath(dir, n));
#ifdef _WIN32
        MoveFileExW(plat_widen(part).c_str(), plat_widen(joinPath(dir, fname)).c_str(), MOVEFILE_REPLACE_EXISTING);
#else
        rename(part.c_str(), joinPath(dir, fname).c_str());
#endif
        if (!nes) fetchDat(dir, g, cfgUrl);
    }
    {
        std::lock_guard<std::mutex> lk(mu_);
        err_ = ok ? "" : err;
    }
    ok_ = ok;
    running_ = false;
    finished_ = true;
}

}  // namespace fba
