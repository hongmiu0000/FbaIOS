#include "gamedb.h"
#include "util.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <vector>
#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace fba {

void GameDb::load(const std::string& path) {
    m_.clear();
    for (auto& line : split(readFile(path), '\n')) {
        auto f = split(line, '\t');
        if (f.size() < 6 || f[0].empty()) continue;
        GameMeta g;
        g.name = f[0]; g.title = f[1]; g.year = f[2]; g.company = f[3]; g.parent = f[4]; g.hardware = f[5];
        m_[g.name] = g;
    }
}

int consoleSysOf(const std::string& fileName) {
    static const std::set<std::string> nes = {"nes", "fds", "unf", "unif"}, snes = {"sfc", "smc", "fig", "swc", "bs"},
                                        ps1 = {"cue", "chd", "pbp", "m3u", "ccd", "iso"};   // giống Systems.PS1_EXT Android
    auto dot = fileName.find_last_of('.');
    if (dot == std::string::npos) return SYS_ARCADE;
    std::string ext = lower(fileName.substr(dot + 1));
    return nes.count(ext) ? SYS_NES : snes.count(ext) ? SYS_SNES : ps1.count(ext) ? SYS_PS1 : SYS_ARCADE;
}

#ifdef FBA_IOS
/** Đĩa PS2? Đọc SYSTEM.CNF ở thư mục gốc ISO9660 (sector 2048 hoặc thô 2352): có dòng BOOT2 = PS2 (giống Systems.cnfIsPs2 Android).
 *  iOS không có lõi PS2 => ẩn đĩa PS2 khỏi danh sách. Không đọc được => false. */
static bool cnfIsPs2(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long long len = ftell(f);
    auto le32 = [](const unsigned char* p) { return (long long)p[0] | ((long long)p[1] << 8) | ((long long)p[2] << 16) | ((long long)p[3] << 24); };
    std::vector<std::pair<int, int>> layouts = len % 2352 == 0 ? std::vector<std::pair<int, int>>{{2352, 24}, {2352, 16}, {2048, 0}}
                                                               : std::vector<std::pair<int, int>>{{2048, 0}, {2352, 24}, {2352, 16}};
    bool ps2 = false, done = false;
    for (auto& L : layouts) {
        if (done) break;
        auto sector = [&](long long lba, unsigned char* b) {
            long long pos = lba * L.first + L.second;
            if (pos < 0 || pos + 2048 > len) return false;
            fseek(f, (long)pos, SEEK_SET);
            return fread(b, 1, 2048, f) == 2048;
        };
        unsigned char pvd[2048], d[2048], cnf[2048];
        if (!sector(16, pvd) || pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5)) continue;
        done = true;
        long long lba = le32(pvd + 158), left = std::max(2048LL, std::min(2048LL * 16, le32(pvd + 166)));
        for (; left > 0 && sector(lba, d); ++lba, left -= 2048) {
            for (int i = 0; i < 2048 - 33;) {
                int rl = d[i];
                if (!rl) break;
                int nl = std::min((int)d[i + 32], 2048 - i - 33);
                std::string name((const char*)d + i + 33, (size_t)nl);
                name = name.substr(0, name.find(';'));
                if (lower(name) == "system.cnf") {
                    if (sector(le32(d + i + 2), cnf)) {
                        std::string t((const char*)cnf, (size_t)std::min(2048LL, std::max(0LL, le32(d + i + 10))));
                        for (auto& ln : split(t, '\n')) {
                            std::string k = lower(trim(ln));
                            if (k.rfind("boot2", 0) == 0 && trim(k.substr(5)).rfind("=", 0) == 0) ps2 = true;
                        }
                    }
                    left = 0;
                    break;
                }
                i += rl;
            }
        }
    }
    fclose(f);
    return ps2;
}

/** File dữ liệu đầu tiên trong .cue (dòng FILE "…"). */
static std::string cueFirstFile(const std::string& cue) {
    std::string t = readFile(cue).substr(0, 65536);
    for (auto& ln : split(t, '\n')) {
        std::string s = trim(ln);
        if (lower(s).rfind("file", 0) != 0) continue;
        s = trim(s.substr(4));
        std::string n;
        if (!s.empty() && s[0] == '"') { auto e = s.find('"', 1); n = s.substr(1, e == std::string::npos ? std::string::npos : e - 1); }
        else n = s.substr(0, s.find(' '));
        size_t sl = n.find_last_of("/\\");
        if (sl != std::string::npos) n = n.substr(sl + 1);
        std::string dir = cue.substr(0, cue.find_last_of('/'));
        std::string p = joinPath(dir, n);
        if (fileExists(p)) return p;
        for (auto& x : listDir(dir)) if (lower(x) == lower(n)) return joinPath(dir, x);
        return "";
    }
    return "";
}
#endif

bool isSymlinkPath(const std::string& path) {
#ifndef _WIN32
    struct stat st;
    return lstat(path.c_str(), &st) == 0 && S_ISLNK(st.st_mode);
#else
    (void)path;
    return false;
#endif
}

bool isHiddenRomFolder(const std::string& name) {
    if (name.empty() || name[0] == '.') return true;
    std::string l = lower(name);
    return l == "romdata" || l == "romdata_auto" || l == "ips" || l == "icon" || l == "icons" || l == "cheats" || l == "__macosx";
}

std::vector<RomEntry> scanRoms(const std::string& dir, const GameDb& db) {
    static const std::set<std::string> bios = {"neogeo", "pgm", "qsound", "decocass", "isgsm", "midssio", "nmk004", "ym2608",
                                               "cchip", "bubsys", "skns", "namcoc69", "namcoc70", "namcoc75", "neocdz", "spec128"};
    std::vector<RomEntry> out;
#ifdef FBA_IOS
    // PS1: đĩa đã nằm trong danh sách .m3u (nhiều đĩa) thì ẩn, chỉ hiện .m3u
    std::set<std::string> inM3u;
    for (auto& n : listDir(dir))
        if (endsWithI(n, ".m3u"))
            for (auto& ln : split(readFile(joinPath(dir, n)), '\n')) {
                std::string s = trim(ln);
                if (s.empty() || s[0] == '#') continue;
                size_t sl = s.find_last_of("/\\");
                inM3u.insert(lower(sl == std::string::npos ? s : s.substr(sl + 1)));
            }
#endif
    for (auto& n : listDir(dir)) {
        if (isSymlinkPath(joinPath(dir, n))) continue;   // liên kết tạm của app (game ở thư mục con) không phải game
#ifdef FBA_IOS
        if (endsWithI(n, ".pak")) {   // OpenBOR (lõi AnyBOR): nạp thẳng file .pak
            RomEntry e;
            e.set = e.title = stemOf(n);
            e.file = joinPath(dir, n);
            e.known = e.pak = true;
            out.push_back(e);
            continue;
        }
        if (int sys = consoleSysOf(n)) {   // ROM NES / SNES để rời (lõi fceumm / snes9x), đĩa PS1 (PCSX ReARMed)
            if (sys == SYS_PS1) {
                if (inM3u.count(lower(n))) continue;
                std::string p = joinPath(dir, n);
                if (endsWithI(n, ".iso") && cnfIsPs2(p)) continue;   // đĩa PS2: iOS không chạy được
                if (endsWithI(n, ".cue")) { std::string b = cueFirstFile(p); if (!b.empty() && cnfIsPs2(b)) continue; }
            }
            RomEntry e;
            e.set = e.title = stemOf(n);
            e.file = joinPath(dir, n);
            e.known = true;
            e.sys = sys;
            out.push_back(e);
            continue;
        }
#endif
        if (!endsWithI(n, ".zip")) continue;
        RomEntry e;
        e.set = stemOf(n);
        if (bios.count(lower(e.set))) continue;
        e.file = joinPath(dir, n);
        auto g = db.get(e.set);
#ifdef FBA_IOS
        if (!g) {   // zip không phải game FBNeo: chứa đúng 1 ROM NES / SNES => game máy nhà
            std::vector<ZipEntry> list;
            int sys = 0, files = 0;
            std::string inner;
            if (zipList(e.file, list))
                for (auto& z : list) {
                    if (z.dir) continue;
                    ++files;
                    int s = consoleSysOf(z.name);
                    if (s == SYS_NES || s == SYS_SNES) { sys = s; inner = z.name; }   // đĩa PS1 trong zip: không hỗ trợ (như Android)
                }
            if (sys && files <= 3) {   // cho phép kèm file đọc thêm (.txt / .nfo)
                e.title = e.set;
                e.known = true;
                e.sys = sys;
                e.inner = inner;
                out.push_back(e);
                continue;
            }
        }
#endif
        e.known = g != nullptr;
        e.title = g ? g->title : e.set;
        if (!g && Fbao::isSet(e.set)) { e.known = true; e.title = Fbao::title(e.set); }   // bản FBAO (lõi riêng, khoá IGW)
        out.push_back(e);
    }
    std::sort(out.begin(), out.end(), [](const RomEntry& a, const RomEntry& b) { return lower(a.title) < lower(b.title); });
    return out;
}

std::vector<RomEntry> scanRomsTree(const std::string& root, const GameDb& db, std::vector<std::string>* folders,
                                   std::map<std::string, std::string>* zipIndex) {
    std::vector<RomEntry> all;
    int dirs = 0;
    std::function<void(const std::string&, const std::string&, int)> walk = [&](const std::string& abs, const std::string& rel, int depth) {
        for (auto& e : scanRoms(abs, db)) {
            e.dir = rel;
            e.mtime = fileMtime(e.file);
            e.size = fileSize(e.file);
            all.push_back(std::move(e));
        }
        if (depth >= 6) return;
        auto names = listDir(abs);
        std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
        if (zipIndex && !rel.empty())
            for (auto& n : names)
                if (endsWithI(n, ".zip") && !isSymlinkPath(joinPath(abs, n))) zipIndex->emplace(lower(n), joinPath(abs, n));
        for (auto& n : names) {
            if (isHiddenRomFolder(n)) continue;
            std::string path = joinPath(abs, n);
            if (!isDir(path) || isSymlinkPath(path)) continue;
            if (++dirs > 600) return;
            std::string r2 = rel.empty() ? n : rel + "/" + n;
            if (folders) folders->push_back(r2);
            walk(path, r2, depth + 1);
        }
    };
    walk(root, "", 0);
    return all;
}

}  // namespace fba
