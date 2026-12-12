#include "romdata.h"
#include "fbao.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <vector>

#include "gamedb.h"
#include "patches.h"
#include "rommatch.h"
#include "util.h"

namespace fba {

namespace {
struct RdRom { std::string name; long long offset = 0, len = 0; uint32_t crc = 0; std::string type; };

/** Tách token giống _strqtoken của FBNeo. */
std::vector<std::string> qtokens(const std::string& line) {
    const std::string delim = " \t\r\n,%:|{}";
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        char c = line[i];
        if (delim.find(c) != std::string::npos) { ++i; continue; }
        if (c == '"') {
            size_t e = line.find('"', i + 1);
            if (e == std::string::npos) e = line.size();
            out.push_back(line.substr(i + 1, e - i - 1));
            i = e + 1;
        } else {
            size_t j = i;
            while (j < line.size() && delim.find(line[j]) == std::string::npos && line[j] != '"') ++j;
            out.push_back(line.substr(i, j - i));
            i = j;
        }
    }
    return out;
}

bool isLegacy(const std::string& text) {
    bool br = false, head = false;
    for (auto& l : split(text, '\n')) {
        std::string t = trim(l);
        if (startsWith(t, "\xEF\xBB\xBF")) t = t.substr(3);
        if (startsWith(t, "[")) br = true;
        std::string lt = lower(t);
        if (startsWith(lt, "romname") || startsWith(lt, "system")) head = true;
    }
    return br && head;
}

std::string sysKey(std::string s) {
    s = lower(s);
    s.erase(std::remove_if(s.begin(), s.end(), [](char c) { return c == ' ' || c == '-'; }), s.end());
    return s;
}

/** Chuyển file kiểu app cũ => RomData FBNeo. */
std::string convertLegacy(const std::string& text, const std::string& srcName, const std::string& zip, const std::string& set, std::string& err) {
    std::map<std::string, std::string> head;
    std::vector<RdRom> roms;
    std::string section;
    bool inSection = false;
    for (auto& raw : split(text, '\n')) {
        std::string line = trim(raw);
        if (startsWith(line, "\xEF\xBB\xBF")) line = line.substr(3);
        if (line.empty() || line[0] == '%' || line[0] == '#' || startsWith(line, "//")) continue;
        if (line[0] == '[' && line.find(']') != std::string::npos) {
            section = lower(line.substr(1, line.find(']') - 1));
            section.erase(std::remove(section.begin(), section.end(), ' '), section.end());
            inSection = true;
            continue;
        }
        if (!inSection || section == "system") {
            size_t c = line.find(':');
            std::string k = lower(trim(line.substr(0, c))), v = c == std::string::npos ? "" : trim(line.substr(c + 1));
            if (!k.empty()) head[k] = v;
            continue;
        }
        auto p = split(line, ',');
        for (auto& x : p) x = trim(x);
        if (p.empty() || p[0].empty()) continue;
        RdRom r;
        r.name = p[0];
        r.offset = p.size() > 1 ? strtoll(p[1].c_str(), nullptr, 16) : 0;
        r.len = p.size() > 2 ? strtoll(p[2].c_str(), nullptr, 16) : 0;
        r.crc = p.size() > 3 ? (uint32_t)strtoul(p[3].c_str(), nullptr, 16) : 0;
        r.type = section;
        roms.push_back(r);
    }
    std::string system = head["system"], parent = head["parent"], romName = head["romname"];
    std::string drv = !parent.empty() ? parent : !romName.empty() ? romName : set;
    std::string sys = sysKey(system);
    std::vector<std::pair<RdRom, std::string>> items;
    static const std::map<std::string, std::string> PGM = {
        {"program", "1 | BRF_PRG | BRF_ESS"}, {"tile", "2 | BRF_GRA"}, {"spritedata", "3 | BRF_GRA"}, {"spritemasks", "4 | BRF_GRA"},
        {"samples", "5 | BRF_SND"}, {"internalarm7", "7 | BRF_PRG | BRF_ESS"}, {"externalarm7", "8 | BRF_PRG | BRF_ESS"}, {"protection", "9 | BRF_PRG | BRF_ESS"}};
    if (sys == "pgm" || sys == "igspgm" || sys == "polygamemaster") {
        for (auto& r : roms) { auto it = PGM.find(r.type); if (it != PGM.end()) items.push_back({r, it->second}); }
    } else if (sys == "cps1" || sys == "cps" || sys == "cpsq" || sys == "cps1q" || sys == "cps1qsound" || sys == "cpsqsound") {
        bool qs = sys.find('q') != std::string::npos;
        auto sec = [&](std::initializer_list<const char*> names) {
            std::vector<RdRom> v;
            for (auto& r : roms) for (auto* n : names) if (r.type == n) v.push_back(r);
            std::stable_sort(v.begin(), v.end(), [](const RdRom& a, const RdRom& b) { return a.offset < b.offset; });
            return v;
        };
        auto prog = sec({"program", "68k", "maincpu", "cpu"});
        bool byteSplit = false;
        for (auto& r : prog) if (r.offset % 2 == 1) byteSplit = true;
        std::string pt = byteSplit ? "BRF_ESS | BRF_PRG | CPS1_68K_PROGRAM_BYTESWAP" : "BRF_ESS | BRF_PRG | CPS1_68K_PROGRAM_NO_BYTESWAP";
        for (auto& r : prog) items.push_back({r, pt});
        for (auto& r : sec({"graphics", "gfx", "tiles"})) items.push_back({r, "BRF_GRA | CPS1_TILES"});
        for (auto& r : sec({"z80", "audiocpu", "sound"})) items.push_back({r, "BRF_PRG | CPS1_Z80_PROGRAM"});
        for (auto& r : sec({"samples", "qsound", "oki"})) items.push_back({r, qs ? "BRF_SND | CPS1_QSOUND_SAMPLES" : "BRF_SND | CPS1_OKIM6295_SAMPLES"});
    } else if (sys == "neo" || sys == "neogeo" || sys == "mvs" || sys == "aes") {
        // theo offset; file đồ hoạ ghi đè lên cùng offset (vd 265-c9 đè c3) thì bỏ, lõi nạp tuần tự theo cặp
        auto sec = [&](std::initializer_list<const char*> names) {
            std::vector<RdRom> v;
            for (auto& r : roms) for (auto* n : names) if (r.type == n) v.push_back(r);
            std::stable_sort(v.begin(), v.end(), [](const RdRom& a, const RdRom& b) { return a.offset < b.offset; });
            return v;
        };
        for (auto& r : sec({"program", "68k", "maincpu", "cpu"})) items.push_back({r, "1 | BRF_ESS | BRF_PRG"});
        for (auto& r : sec({"text", "fix", "sfix"})) items.push_back({r, "2 | BRF_GRA"});
        std::set<long long> seen;
        for (auto& r : sec({"graphics", "gfx", "sprites"})) if (seen.insert(r.offset).second) items.push_back({r, "3 | BRF_GRA"});
        for (auto& r : sec({"z80", "audiocpu", "sound"})) items.push_back({r, "4 | BRF_ESS | BRF_PRG"});
        for (auto& r : sec({"samples", "adpcma", "ymsnd"})) items.push_back({r, "5 | BRF_SND"});
        for (auto& r : sec({"adpcmb", "deltat"})) items.push_back({r, "6 | BRF_SND"});
    } else {
        err = "Hệ máy \"" + system + "\" trong file " + srcName + " chưa được hỗ trợ tự chuyển đổi.";
        return "";
    }
    // CRC / kích thước thật lấy từ zip
    std::vector<ZipEntry> es;
    zipList(zip, es);
    std::map<std::string, std::pair<long long, uint32_t>> real;
    std::map<std::string, std::string> realName;
    for (auto& e : es) {
        if (e.dir) continue;
        std::string n = e.name.substr(e.name.find_last_of('/') + 1);
        real[lower(n)] = {(long long)e.size, e.crc};
        realName[lower(n)] = n;
    }
    std::map<std::string, bool> referenced;
    for (auto& r : roms) referenced[lower(r.name)] = true;
    std::map<std::string, std::pair<long long, uint32_t>> spare;
    for (auto& [k, v] : real) if (!referenced.count(k) && !endsWithI(k, ".txt")) spare[k] = v;
    std::string out = "// Tự chuyển từ " + srcName + "\nZipName: " + set + "\nDrvName: " + drv + "\n";
    std::string full = head["game"];
    if (!full.empty()) { std::replace(full.begin(), full.end(), '"', '\''); out += "FullName: \"" + full + "\"\n"; }
    std::vector<std::string> missing;
    for (auto& [r, type] : items) {
        std::string name = r.name;
        auto it = real.find(lower(r.name));
        long long len = r.len; uint32_t crc = r.crc;
        bool found = it != real.end();
        if (found) { len = it->second.first; crc = it->second.second; }
        else if (r.len > 0) {
            for (auto s = spare.begin(); s != spare.end(); ++s)
                if (s->second.first == r.len && (r.crc == 0 || s->second.second == r.crc)) {
                    name = realName[s->first]; len = s->second.first; crc = s->second.second; found = true; spare.erase(s); break;
                }
        }
        if (!found) missing.push_back(r.name);
        char b[64];
        snprintf(b, sizeof b, "\", 0x%llx, 0x%08x, ", len, crc);
        out += "\"" + name + b + type + "\n";
    }
    if (!missing.empty()) {
        err = "Trong " + set + ".zip thiếu các file:";
        for (auto& m : missing) err += " " + m;
        return "";
    }
    return out;
}

/** Định dạng FBNeo: ép ZipName = set. */
std::string fixZipName(const std::string& text, const std::string& set) {
    std::string tags, rest;
    for (auto& l : split(text, '\n')) {
        if (startsWith(l, "//@")) { tags += l + "\n"; continue; }   // //@base, //@merge giữ ở đầu
        auto t = qtokens(l);
        if (!t.empty() && lower(t[0]) == "zipname") continue;
        rest += l + "\n";
    }
    return tags + "ZipName: " + set + "\n" + rest;
}

bool hasDrv(const std::string& text) {
    for (auto& l : split(text, '\n')) { auto t = qtokens(l); if (t.size() > 1 && lower(t[0]) == "drvname") return true; }
    return false;
}
}  // namespace

bool isCoreOnlyDriver(const std::string& set, const Patches* patches) {
    std::string s = lower(set);
    if (Fbao::isCoreOnly(s)) return true;   // kovytzy3, kovpluststd78, kovshpdde, kovytzyxcs32/34 + bản FBAO
    return patches && patches->coreDrivers().count(s) > 0;
}

std::string findRomData(const std::string& romDir, const std::string& set, const GameDb& db, Patches* patches, std::string& err, bool* autoOrPatch) {
    err.clear();
    if (autoOrPatch) *autoOrPatch = false;
    std::string zip;
    for (auto& n : listDir(romDir)) if (lower(n) == lower(set + ".zip")) zip = joinPath(romDir, n);
    if (zip.empty()) return "";
    auto use = [&](const std::string& text, const std::string& src) -> std::string {
        if (isLegacy(text)) return convertLegacy(text, src, zip, set, err);
        if (!hasDrv(text)) { err = src + " không có dòng DrvName"; return ""; }
        // giữ các dòng //@base / //@merge ở đầu
        return fixZipName(text, set);
    };
    // driver người dùng tự chọn (romdata_auto, đã khoá) được ưu tiên hơn mọi file khác
    if (!RomMatch::pinnedDriver(romDir, set).empty()) {
        if (autoOrPatch) *autoOrPatch = true;
        return use(readFile(joinPath(joinPath(romDir, "romdata_auto"), set + ".dat")), set + ".dat");
    }
    if (false) return use(readFile(joinPath(joinPath(romDir, "romdata_auto"), set + ".dat")), set + ".dat");
    for (auto* d : {".romdata", "romdata"}) {
        std::string dir = joinPath(romDir, d);
        for (auto& n : listDir(dir)) if (lower(n) == lower(set + ".dat")) {
            std::string text = readFile(joinPath(dir, n));
            // .dat của app khác trỏ tới driver lõi không có (vd RomName = tên zip hack): bỏ qua, để bản vá / tự nhận dạng lo
            std::string drv;
            if (isLegacy(text)) {
                for (auto& l : split(text, '\n')) {
                    std::string t = trim(l), lt = lower(t);
                    if (startsWith(lt, "parent") && t.find(':') != std::string::npos) { std::string v = trim(t.substr(t.find(':') + 1)); if (!v.empty()) { drv = v; break; } }
                    if (startsWith(lt, "romname") && t.find(':') != std::string::npos && drv.empty()) drv = trim(t.substr(t.find(':') + 1));
                }
            } else {
                for (auto& l : split(text, '\n')) { auto t = qtokens(l); if (t.size() > 1 && lower(t[0]) == "drvname") { drv = t[1]; break; } }
            }
            if (!drv.empty() && !db.has(drv) && !isCoreOnlyDriver(drv, patches)) break;
            return use(text, n);
        }
    }
    if (patches) {
        std::string t = patches->datFor(romDir, set, db);
        if (!t.empty()) { if (autoOrPatch) *autoOrPatch = true; return use(t, set + ".dat (bản vá)"); }
    }
    // .dat kiểu app cũ nằm trong zip
    std::vector<ZipEntry> es;
    if (zipList(zip, es)) {
        std::vector<std::string> dats;
        for (auto& e : es) if (!e.dir && endsWithI(e.name, ".dat") && e.size > 0 && e.size <= 65536) dats.push_back(e.name.substr(e.name.find_last_of('/') + 1));
        std::string pick;
        for (auto& d : dats) if (lower(d) == lower(set + ".dat")) pick = d;
        if (pick.empty() && dats.size() == 1) pick = dats[0];
        std::string text;
        if (!pick.empty() && zipReadEntry(zip, pick, text, 65536) && isLegacy(text)) return use(text, pick);
    }
    // tự nhận dạng: so file trong zip với mọi driver FBNeo
    if (!db.has(set)) { if (autoOrPatch) *autoOrPatch = true; return RomMatch::ensureAuto(romDir, set, err); }
    return "";
}

}  // namespace fba
