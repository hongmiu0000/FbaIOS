#include "savepatch.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <regex>
#include <thread>

#include "http.h"
#include "json.h"
#include "romcloud.h"
#include "util.h"

namespace fba {

static const std::regex kDefaultEngine("6330-[il]ns-010g", std::regex::icase);

/** <saves>/AnyBOR/<game> (không phân biệt hoa / thường). */
static std::string gameDir(const std::string& savesRoot, const std::string& game) {
    std::string base = joinPath(savesRoot, "AnyBOR");
    std::string d = joinPath(base, game);
    if (isDir(d)) return d;
    std::string want = lower(trim(game));
    for (auto& n : listDir(base)) if (lower(trim(n)) == want && isDir(joinPath(base, n))) return joinPath(base, n);
    return "";
}

static long long newest(const std::string& d) {
    long long t = fileMtime(d);
    for (auto& n : listDir(d)) t = std::max(t, fileMtime(joinPath(d, n)));
    return t;
}

std::vector<std::string> SavePatch::targets(const std::string& savesRoot, const std::string& game, bool all) {
    std::vector<std::pair<long long, std::string>> dirs;
    std::string g = gameDir(savesRoot, game);
    if (g.empty()) return {};
    for (auto& eng : listDir(g)) {
        std::string e = joinPath(g, eng);
        if (!isDir(e)) continue;
        for (auto& s : listDir(e))
            if (lower(s) == "saves" && isDir(joinPath(e, s))) { dirs.push_back({newest(joinPath(e, s)), joinPath(e, s)}); break; }
    }
    std::sort(dirs.begin(), dirs.end(), [](auto& a, auto& b) { return a.first > b.first; });
    std::vector<std::string> out;
    for (auto& d : dirs) out.push_back(d.second);
    if (out.empty() || all) return out;
    for (auto& d : out) {
        std::string eng = baseName(d.substr(0, d.find_last_of('/')));
        if (std::regex_match(eng, kDefaultEngine)) return {d};
    }
    return {out.front()};
}

static std::string stampOf(const SavePatch::Hit& h) { return h.id + ":" + std::to_string(h.size); }
static std::string markerOf(const std::string& d, const std::string& name) { return joinPath(d, "." + name + ".fullchar"); }

bool SavePatch::patched(const std::string& savesRoot, const std::string& game, const Hit& h, bool all) {
    auto t = targets(savesRoot, game, all);
    if (t.empty()) return false;
    for (auto& d : t)
        if (!fileExists(joinPath(d, h.name)) || trim(readFile(markerOf(d, h.name))) != stampOf(h)) return false;
    return true;
}

void SavePatch::check(const std::string& game) {
    if (state_ == CHECKING || state_ == DOWNLOADING) return;
    {
        std::lock_guard<std::mutex> l(mu_);
        game_ = game; hit_ = Hit(); msg_.clear();
    }
    state_ = CHECKING;
    std::thread([this, game] {
        const char* cfg = getenv("FBA_CONFIG_URL") ? getenv("FBA_CONFIG_URL") : CONFIG_URL;
        std::string url = std::string(cfg) + (strchr(cfg, '?') ? "&" : "?") + "action=sav&name=" + urlEncode(game + ".sav");
        std::string body, err;
        if (!httpGet(url, body, err)) {
            std::lock_guard<std::mutex> l(mu_);
            if (game_ != game) return;
            msg_ = err.empty() ? "Không kết nối được máy chủ" : err; state_ = ERROR; return;
        }
        Json j = Json::parse(body);
        std::lock_guard<std::mutex> l(mu_);
        if (game_ != game) return;
        std::string name = j["name"].str();
        if (j["found"].str() == "true" && endsWithI(name, ".sav")) {
            hit_.id = j["id"].str(); hit_.name = name; hit_.size = j["size"].i64();
            state_ = FOUND;
        } else state_ = NONE;
    }).detach();
}

void SavePatch::install(const std::string& savesRoot, bool all) {
    if (state_ != FOUND && state_ != DONE && state_ != ERROR) return;
    Hit h = hit();
    std::string game = this->game();
    if (h.id.empty()) return;
    auto dirs = targets(savesRoot, game, all);
    if (dirs.empty()) { std::lock_guard<std::mutex> l(mu_); msg_ = "Chưa có thư mục lưu: hãy chạy game, chọn nhân vật rồi thoát ra."; return; }
    cancel_ = false; progress_ = 0;
    state_ = DOWNLOADING;
    std::thread([this, h, dirs, savesRoot] {
        std::string part = joinPath(savesRoot, "fullchar.sav.part"), err, ctype;
        auto fail = [&](const std::string& m) {
            removeTree(part);
            std::lock_guard<std::mutex> l(mu_);
            msg_ = m; state_ = cancel_ ? FOUND : ERROR;
        };
        bool ok = httpDownload(driveDirectUrl(h.id), part,
                               [this, h](uint64_t got, uint64_t total) {
                                   uint64_t t = total ? total : (uint64_t)std::max(0LL, h.size);
                                   if (t) progress_ = (float)got / (float)t;
                               }, cancel_, err, ctype);
        if (!ok) { fail(err); return; }
        if (startsWith(ctype, "text/html")) { fail("Drive từ chối tải (file chưa chia sẻ công khai, hoặc đã hết lượt tải trong ngày)"); return; }
        long long sz = fileSize(part);
        if (sz <= 0 || (h.size > 0 && sz != h.size)) { fail("File tải về không đủ dung lượng, hãy thử lại"); return; }
        std::string data = readFile(part);
        for (auto& d : dirs) {
            for (auto& n : listDir(d))   // giữ bản cũ (kể cả khác hoa / thường) => .bak
                if (lower(n) == lower(h.name)) { removeTree(joinPath(d, n + ".bak")); renamePath(joinPath(d, n), joinPath(d, n + ".bak")); }
            if (!writeFile(joinPath(d, h.name), data)) { fail("Không ghi được vào " + d); return; }
            writeFile(markerOf(d, h.name), stampOf(h));
        }
        removeTree(part);
        std::lock_guard<std::mutex> l(mu_);
        msg_ = "Đã chép " + h.name + " vào " + std::to_string(dirs.size()) + " thư mục engine (bản cũ giữ thành .bak).";
        state_ = DONE;
    }).detach();
}

}  // namespace fba
