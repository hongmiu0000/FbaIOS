#include "patches.h"

#include <algorithm>
#include <cstring>
#include <ctime>
#include <map>
#include <regex>
#include <set>

#include "gamedb.h"
#include "http.h"
#include "json.h"
#include "romcloud.h"
#include "util.h"

namespace fba {

namespace {
const char* MANIFEST = ".manifest";
const char* NOTE_FILE = "thongbao.txt";
const char* CORE_DRIVERS_FILE = "coredrivers.txt";
const char* DEFAULT_NOTE = "Đã hiển thị đúng, đã chơi được bình thường.";
const long long MIN_GAP = 10 * 60;   // giống bản Android 1.0.9

bool allowed(const std::string& p) {
    if (p.empty() || p.find("..") != std::string::npos || p[0] == '/' || p.find('\\') != std::string::npos || p[0] == '.') return false;
    std::string low = lower(p);
    int slashes = (int)std::count(low.begin(), low.end(), '/');
    return low == "romindex.bin" || low == NOTE_FILE || low == CORE_DRIVERS_FILE ||
           (startsWith(low, "romdata/") && endsWithI(low, ".dat") && slashes == 1) ||
           (startsWith(low, "cheats/") && (endsWithI(low, ".ini") || endsWithI(low, ".dat") || endsWithI(low, ".zip")) && slashes == 1) ||
           (low == "cores/win64/fbneo_libretro.dll") ||
           (low == "cores/win64/fbao_libretro.dll") ||
           (low == "cores/win64/corever.txt");
}
}  // namespace

std::string Patches::dir() const { return joinPath(base_, "patch"); }
std::string Patches::cheatDir() const { return joinPath(dir(), "cheats"); }
// So phiên bản "a.b.c": a<b => -1, a>b => 1, bằng => 0.
static int cmpVer(const std::string& a, const std::string& b) {
    auto pa = split(a, '.'), pb = split(b, '.');
    for (size_t i = 0; i < std::max(pa.size(), pb.size()); ++i) {
        int x = i < pa.size() ? atoi(pa[i].c_str()) : 0, y = i < pb.size() ? atoi(pb[i].c_str()) : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

// corever.txt (trong thư mục vá) = phiên bản app sẽ kèm lõi vá đó. App hiện tại >= nó => app đã có lõi mới, bỏ lõi vá.
bool Patches::coreSuperseded() const {
    std::string cv = trim(readFile(joinPath(joinPath(joinPath(dir(), "cores"), "win64"), "corever.txt")));
    return !cv.empty() && !appVer_.empty() && cmpVer(appVer_, cv) >= 0;
}

std::string Patches::core() const {
    if (coreSuperseded()) return "";
    std::string c = joinPath(joinPath(joinPath(dir(), "cores"), "win64"), "fbneo_libretro.dll");
#ifdef _WIN32
    if (fileExists(c) && fileSize(c) > 1000000) return c;
#endif
    (void)c;
    return "";
}

std::string Patches::fbaoCore() const {
    if (coreSuperseded()) return "";
    std::string c = joinPath(joinPath(joinPath(dir(), "cores"), "win64"), "fbao_libretro.dll");
#ifdef _WIN32
    if (fileExists(c) && fileSize(c) > 1000000) return c;
#endif
    (void)c;
    return "";
}

std::set<std::string> Patches::coreDrivers() const {
    std::set<std::string> out;
    for (auto& l : split(readFile(joinPath(dir(), CORE_DRIVERS_FILE)), '\n')) {
        std::string t = trim(l);
        if (startsWith(t, "\xEF\xBB\xBF")) t = trim(t.substr(3));
        if (!t.empty() && t[0] != '#') out.insert(lower(t));
    }
    return out;
}

void Patches::sync(bool force) {
    if (running_.exchange(true)) return;
    if (th_.joinable()) th_.join();
    th_ = std::thread([this, force] {
        std::string last = joinPath(dir(), ".last");
        long long t = (long long)time(nullptr);
        long long prev = atoll(readFile(last).c_str());
        if (force || t - prev >= MIN_GAP || t < prev) {
            makeDirs(dir());
            int r = syncNow();
            lastResult_ = r;
            if (r >= 0) writeFile(last, std::to_string(t));
        } else lastResult_ = 0;
        running_ = false;
    });
}

static const char* configUrl() { return getenv("FBA_CONFIG_URL") ? getenv("FBA_CONFIG_URL") : CONFIG_URL; }

static std::vector<Patches::Note> parseNotes(const std::string& body, bool& ok) {
    std::vector<Patches::Note> out;
    Json j = Json::parse(body);
    ok = j.type == Json::OBJ && j["items"].type == Json::ARR;
    if (!ok) return out;
    auto& arr = j["items"];
    for (size_t i = 0; i < arr.size(); ++i) out.push_back({arr[i]["title"].str(), arr[i]["text"].str()});
    return out;
}

void Patches::fetchNotes() {
    NotesState cur = notesState_.load();
    if (cur == NOTES_LOADING) return;
    if (notesTh_.joinable()) notesTh_.join();
    notesState_ = NOTES_LOADING;
    notesTh_ = std::thread([this] {
        const char* cfg = configUrl();
        std::string body, err;
        bool ok = httpGet(std::string(cfg) + (strchr(cfg, '?') ? "&" : "?") + "action=patchnotes&t=" + std::to_string((long long)time(nullptr)), body, err);
        if (ok) parseNotes(body, ok);
        if (ok) {
            std::lock_guard<std::mutex> lk(notesMu_);
            writeFile(joinPath(base_, "patchnotes.json"), body);   // không để trong patch/ (thư mục đồng bộ với Drive)
        }
        notesState_ = ok ? NOTES_OK : NOTES_FAIL;
    });
}

std::vector<Patches::Note> Patches::notes(bool* hasCache) {
    std::lock_guard<std::mutex> lk(notesMu_);
    bool ok = false;
    auto v = parseNotes(readFile(joinPath(base_, "patchnotes.json")), ok);
    if (hasCache) *hasCache = ok;
    return v;
}

int Patches::syncNow() {
    const char* cfg = configUrl();
    std::string body, err;
    if (!httpGet(std::string(cfg) + (strchr(cfg, '?') ? "&" : "?") + "action=patches&t=" + std::to_string((long long)time(nullptr)), body, err)) return -1;
    Json j = Json::parse(body);
    if (j.type != Json::OBJ) return -1;
    auto& arr = j["files"];
    std::string mfPath = joinPath(dir(), MANIFEST);
    bool first = !fileExists(mfPath);   // lần tải đầu: không hiện thông báo
    std::map<std::string, std::string> old, now;
    for (auto& l : split(readFile(mfPath), '\n')) { size_t i = l.find('\t'); if (i != std::string::npos && i > 0) old[l.substr(0, i)] = l.substr(i + 1); }
    int changed = 0;
    std::vector<std::string> got;
    for (size_t i = 0; i < arr.size(); ++i) {
        auto& o = arr[i];
        std::string path = o["path"].str();
        if (!allowed(path)) continue;
        std::string plow = lower(path);
        // app đã kèm lõi mới >= bản vá => không tải lõi vá nữa (vòng dọn dẹp bên dưới sẽ xoá bản đã tải)
        if (coreSuperseded() && (plow == "cores/win64/fbneo_libretro.dll" || plow == "cores/win64/fbao_libretro.dll")) continue;
        std::string id = o["id"].str();
        long long size = o["size"].i64(), tt = o["t"].i64();
        if (id.empty() || size <= 0 || size > 200LL * 1024 * 1024) continue;
        std::string sig = id + "\t" + std::to_string(size) + "\t" + std::to_string(tt);
        std::string f = joinPath(dir(), path);
        if (old.count(path) && old[path] == sig && fileSize(f) == size) { now[path] = sig; continue; }
        makeDirs(f.substr(0, f.find_last_of("/\\")));
        std::string part = f + ".part", ct, e2;
        std::atomic<bool> cancel{false};
        bool ok = httpDownload(driveDirectUrl(id), part, [](uint64_t, uint64_t) {}, cancel, e2, ct) && fileSize(part) == size &&
                  lower(ct).find("text/html") == std::string::npos;
        if (ok) {
            std::string head = readHead(part, 4), low = lower(path);
            if (low == "romindex.bin" && !(head.size() >= 2 && (uint8_t)head[0] == 0x1f && (uint8_t)head[1] == 0x8b)) ok = false;
            if (endsWithI(low, ".zip") && head.compare(0, 2, "PK") != 0) ok = false;
            if (endsWithI(low, ".dll") && head.compare(0, 2, "MZ") != 0) ok = false;
        }
        if (ok) {
            removeTree(f);
            writeFile(f, readFile(part));
            now[path] = sig; ++changed; got.push_back(path);
        } else if (old.count(path) && fileExists(f)) now[path] = "-";
        removeTree(part);
    }
    for (auto& [p, s] : old) if (!now.count(p)) { removeTree(joinPath(dir(), p)); ++changed; }
    std::string mf;
    for (auto& [p, s] : now) mf += p + "\t" + s + "\n";
    writeFile(mfPath, mf);
    if (!first) {
        std::set<std::string> items;
        std::string nf = joinPath(dir(), ".notice");
        for (auto& l : split(readFile(nf), '\n')) if (!trim(l).empty()) items.insert(l);
        bool any = false;
        for (auto& p : got) {
            std::string low = lower(p), name = p.substr(p.find('/') + 1);
            name = name.substr(0, name.find_last_of('.'));
            if (startsWith(low, "romdata/")) { items.insert(name); any = true; }
            else if (startsWith(low, "cheats/") && endsWithI(low, ".ini")) { items.insert(name + "\tcheat"); any = true; }
            else if (startsWith(low, "cores/")) { items.insert("\tcore"); any = true; }
            else if (low == NOTE_FILE) any = true;
        }
        if (any) {
            std::string s;
            for (auto& it : items) s += it + "\n";
            writeFile(nf, s);
            writeFile(joinPath(dir(), ".notice_new"), "1");
        }
    }
    return changed;
}

bool Patches::pendingNotice(const GameDb& db, Notice& out) {
    if (readFile(joinPath(dir(), ".notice_new")) != "1") return false;
    out.games.clear();
    std::set<std::string> seen;
    for (auto& l : split(readFile(joinPath(dir(), ".notice")), '\n')) {
        if (trim(l).empty()) continue;
        size_t t = l.find('\t');
        std::string name = l.substr(0, t), kind = t == std::string::npos ? "" : l.substr(t + 1), g;
        if (kind == "core") g = "Lõi giả lập FBNeo";
        else {
            const GameMeta* m = db.get(name);
            g = (m && lower(m->title) != lower(name)) ? name + " — " + m->title : name;
            if (kind == "cheat") g += " (cheat)";
        }
        if (seen.insert(g).second) out.games.push_back(g);
    }
    std::string note = trim(readFile(joinPath(dir(), NOTE_FILE)));
    if (startsWith(note, "\xEF\xBB\xBF")) note = note.substr(3);
    if (note.empty()) note = DEFAULT_NOTE;
    if (out.games.empty() && note == DEFAULT_NOTE) { clearNotice(); return false; }
    out.note = note;
    return true;
}

void Patches::clearNotice() {
    removeTree(joinPath(dir(), ".notice"));
    removeTree(joinPath(dir(), ".notice_new"));
}

std::string Patches::datFor(const std::string& romDir, const std::string& set, const GameDb& db) {
    std::string d = joinPath(dir(), "romdata"), f;
    for (auto& n : listDir(d)) if (lower(n) == lower(set + ".dat")) f = joinPath(d, n);
    if (f.empty()) return "";
    std::string zip;
    for (auto& n : listDir(romDir)) if (lower(n) == lower(set + ".zip")) zip = joinPath(romDir, n);
    if (zip.empty()) return "";
    std::string text = readFile(f);
    // đủ file? (CRC có trong zip / zip driver / zip gốc; CRC 0 thì so tên)
    static const std::regex ROM_LINE("^\\s*\"([^\"]*)\"\\s*,\\s*0x([0-9a-fA-F]+)\\s*,\\s*0x([0-9a-fA-F]+)\\s*,\\s*0x([0-9a-fA-F]+)");
    std::string drv, baseZip;
    std::vector<std::pair<uint32_t, std::string>> need;
    for (auto& l : split(text, '\n')) {
        std::string t = trim(l);
        if (startsWith(lower(t), "drvname:")) drv = trim(t.substr(8));
        if (startsWith(l, "//@base:")) baseZip = trim(l.substr(8));
        std::smatch m;
        if (std::regex_search(l, m, ROM_LINE)) {
            uint32_t type = (uint32_t)strtoul(m[4].str().c_str(), nullptr, 16);
            if (type & ((1u << 28) | (1u << 27))) continue;   // không có / tuỳ chọn
            need.push_back({(uint32_t)strtoul(m[3].str().c_str(), nullptr, 16), lower(m[1].str())});
        }
    }
    std::set<uint32_t> crcs;
    std::set<std::string> names;
    auto add = [&](const std::string& z) {
        std::vector<ZipEntry> es;
        if (zipList(z, es)) for (auto& e : es) { crcs.insert(e.crc); std::string n = e.name.substr(e.name.find_last_of('/') + 1); names.insert(lower(n)); }
    };
    add(zip);
    std::string parent = db.get(drv) ? db.get(drv)->parent : "";
    for (auto& o : {drv, parent, baseZip}) if (!o.empty() && lower(o) != lower(set)) add(joinPath(romDir, o + ".zip"));
    for (auto& n : need) if (!crcs.count(n.first) && !(n.first == 0 && names.count(n.second))) return "";
    return text;
}

}  // namespace fba
