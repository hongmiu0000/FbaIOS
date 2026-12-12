#include "romcloud.h"
#include "gamedb.h"
#include "http.h"
#include "util.h"
#include "rommatch.h"
#include "../core/plat.h"

#include <cstdio>

#include <chrono>
#include <cstdlib>

namespace fba {

const char* CONFIG_URL = "https://script.google.com/macros/s/AKfycbxDq9rHWaJ7_dFu32hhM06ArDcCV-IWANrKIT3h-mJuz7YJmV3auBrWKnVgmtmr2TEftw/exec";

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
        if (!force && haveZip(dir, g)) continue;
        // 1) hỏi Apps Script id file trên Drive
        std::string body;
        auto t = std::chrono::system_clock::now().time_since_epoch().count();
        const char* cfgUrl = getenv("FBA_CONFIG_URL") ? getenv("FBA_CONFIG_URL") : CONFIG_URL;   // thử nghiệm
        if (!httpGet(std::string(cfgUrl) + "?action=rom&name=" + urlEncode(g + ".zip") + "&t=" + std::to_string(t), body, err)) {
            err = "Không hỏi được thư mục ROM trên Drive: " + err; ok = false; break;
        }
        if (jsonValue(body, "found") != "true" || jsonValue(body, "id").empty()) {
            err = "Thư mục ROM trên Drive chưa có " + g + ".zip.\nHãy tải ROM này bằng cách khác rồi chép vào thư mục game.";
            ok = false; break;
        }
        total_ = (uint64_t)atoll(jsonValue(body, "size").c_str());
        // 2) tải file
        std::string part = joinPath(dir, "." + g + ".zip.part"), ct;
        bool dl = httpDownload(driveDirectUrl(jsonValue(body, "id")), part,
                               [&](uint64_t d, uint64_t tot) { done_ = d; if (tot) total_ = tot; }, cancel_, err, ct);
        if (dl) {
            std::string head = readHead(part, 2);
            if (lower(ct).find("text/html") != std::string::npos || head != "PK") {
                dl = false;
                err = "Drive từ chối tải " + g + ".zip (file chưa chia sẻ công khai, hoặc đã hết lượt tải trong ngày).";
            }
        }
        if (!dl) { removeTree(part); ok = false; break; }
        // ghi đè bản cũ (kể cả khác hoa / thường)
        for (auto& n : listDir(dir)) if (lower(n) == lower(g + ".zip")) removeTree(joinPath(dir, n));
#ifdef _WIN32
        MoveFileExW(plat_widen(part).c_str(), plat_widen(joinPath(dir, g + ".zip")).c_str(), MOVEFILE_REPLACE_EXISTING);
#else
        rename(part.c_str(), joinPath(dir, g + ".zip").c_str());
#endif
        fetchDat(dir, g, cfgUrl);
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
