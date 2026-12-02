#include "rommatch.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <regex>
#include <set>
#include <unordered_map>

#include "miniz.h"
#include "util.h"

namespace fba {
namespace RomMatch {

namespace {
const char* AUTO_DIR = "romdata_auto";
const char* AUTO_VER = "//#fmt 4";
const char* PINNED = "//#pinned";
const uint32_t NODUMP = 1u << 28, OPT = 1u << 27;

struct IRom { std::string name; long long len = 0; uint32_t crc = 0; uint32_t type = 0; };
struct IGame { std::string name, parent, full; std::vector<IRom> roms; };
struct Entry { std::string name; long long len = 0; uint32_t crc = 0; };
enum How { CRC, NAME, SIZE, PARENT, BASE, MISSING };
struct Pick { IRom rom; How how; int entry = -1; };   // entry: chỉ số trong ents (-1 = không có)
struct Result {
    const IGame* game = nullptr;
    std::vector<Pick> picks;
    std::vector<int> unused;
    int score = 0;
    std::string base;
    bool extended = false;
    std::vector<Entry> extra;   // file nối thêm (bản nới rộng chương trình)
    int count(How h) const { int n = 0; for (auto& p : picks) if (p.how == h) ++n; return n; }
    int missingRequired() const { int n = 0; for (auto& p : picks) if (p.how == MISSING && !(p.rom.type & OPT)) ++n; return n; }
};
struct Avail {
    std::set<uint32_t> crcs; std::set<std::string> names;
    bool has(const IRom& r) const { return crcs.count(r.crc) || names.count(lower(r.name)); }
};

std::string g_patchIdx, g_bundledIdx, g_stamp;
std::mutex g_mu;
bool g_loaded = false;
std::map<std::string, IGame> g_games;
std::unordered_map<uint32_t, std::vector<const IGame*>> g_byCrc;
std::unordered_map<std::string, std::vector<const IGame*>> g_byName;
std::unordered_map<long long, std::vector<std::pair<const IGame*, const IRom*>>> g_bySize;

bool gunzip(const std::string& in, std::string& out) {
    if (in.size() < 18 || (uint8_t)in[0] != 0x1f || (uint8_t)in[1] != 0x8b) return false;
    uint8_t fl = (uint8_t)in[3];
    size_t p = 10;
    if (fl & 4) { if (p + 2 > in.size()) return false; p += 2 + ((uint8_t)in[p] | ((uint8_t)in[p + 1] << 8)); }
    if (fl & 8) { while (p < in.size() && in[p]) ++p; ++p; }
    if (fl & 16) { while (p < in.size() && in[p]) ++p; ++p; }
    if (fl & 2) p += 2;
    if (p >= in.size()) return false;
    size_t len = 0;
    void* d = tinfl_decompress_mem_to_heap(in.data() + p, in.size() - p, &len, 0);
    if (!d) return false;
    out.assign((const char*)d, len);
    mz_free(d);
    return true;
}

bool loadIndex() {
    if (g_loaded) return !g_games.empty();
    g_loaded = true;
    std::string raw, txt;
    for (auto* f : {&g_patchIdx, &g_bundledIdx}) {
        raw = readFile(*f);
        if (raw.size() > 100 && gunzip(raw, txt)) { g_stamp = f == &g_patchIdx ? "p" + std::to_string(raw.size()) + "_" + std::to_string(fileMtime(*f)) : "apk"; break; }
        txt.clear();
    }
    if (txt.empty()) return false;
    IGame* cur = nullptr;
    size_t pos = 0;
    while (pos < txt.size()) {
        size_t e = txt.find('\n', pos);
        if (e == std::string::npos) e = txt.size();
        std::string l = txt.substr(pos, e - pos);
        pos = e + 1;
        if (l.empty()) continue;
        auto f = split(l, '\t');
        if (f[0] == "G" && f.size() >= 2) {
            IGame g; g.name = f[1]; g.parent = f.size() > 2 && f[2] != "-" ? f[2] : ""; g.full = f.size() > 4 ? f[4] : f[1];
            cur = &(g_games[g.name] = g);
        } else if (f[0] == "R" && f.size() >= 5 && cur) {
            IRom r; r.name = f[1]; r.len = atoll(f[2].c_str()); r.crc = (uint32_t)strtoul(f[3].c_str(), nullptr, 16); r.type = (uint32_t)strtoul(f[4].c_str(), nullptr, 10);
            cur->roms.push_back(r);
        }
    }
    for (auto& [k, g] : g_games)
        for (auto& r : g.roms) {
            if (r.crc) g_byCrc[r.crc].push_back(&g);
            g_byName[lower(r.name)].push_back(&g);
            if (r.len > 0) g_bySize[r.len].push_back({&g, &r});
        }
    return !g_games.empty();
}

std::vector<Entry> entries(const std::string& zip) {
    std::vector<Entry> out;
    std::vector<ZipEntry> es;
    if (!zipList(zip, es)) return out;
    for (auto& e : es) if (!e.dir && e.size > 0) out.push_back({e.name.substr(e.name.find_last_of('/') + 1), (long long)e.size, e.crc});
    return out;
}

std::string zipOf(const std::string& dir, const std::string& set) {
    for (auto& n : listDir(dir)) if (lower(n) == lower(set + ".zip")) return joinPath(dir, n);
    return "";
}

Avail availIn(const std::string& dir, const std::string& set) {
    Avail a;
    if (set.empty()) return a;
    std::string z = zipOf(dir, set);
    if (z.empty()) return a;
    for (auto& e : entries(z)) { a.crcs.insert(e.crc); a.names.insert(lower(e.name)); }
    return a;
}

std::string stem(const std::string& n) { std::string l = lower(n); size_t d = l.rfind('.'); return d == std::string::npos ? l : l.substr(0, d); }
std::string ext(const std::string& n) { std::string l = lower(n); size_t d = l.rfind('.'); return d == std::string::npos ? "" : l.substr(d + 1); }
std::string alnum(const std::string& n) { std::string s; for (char c : stem(n)) if (isalnum((unsigned char)c) || (unsigned char)c >= 0x80) s += c; return s; }

int similarity(const std::string& a, const std::string& b) {
    std::string x = alnum(a), y = alnum(b);
    int best = 0;
    std::vector<int> prev(y.size() + 1, 0), cur(y.size() + 1, 0);
    for (size_t i = 1; i <= x.size(); ++i) {
        for (size_t j = 1; j <= y.size(); ++j) {
            cur[j] = x[i - 1] == y[j - 1] ? prev[j - 1] + 1 : 0;
            best = std::max(best, cur[j]);
        }
        prev = cur;
    }
    return best + (ext(a) == ext(b) ? 1 : 0);
}

/** "Vai trò" trong tên file: chữ cái + 1-2 số đứng sau dấu phân cách (p1, s1, c7, m1, v2…). */
std::set<std::string> roles(const std::string& n) {
    std::set<std::string> out;
    std::string l = lower(n);
    for (size_t i = 0; i < l.size(); ++i) {
        if (!isalpha((unsigned char)l[i]) || (i > 0 && isalnum((unsigned char)l[i - 1]))) continue;
        size_t j = i + 1;
        while (j < l.size() && isdigit((unsigned char)l[j])) ++j;
        if (j - i - 1 < 1 || j - i - 1 > 2) continue;
        std::string d = l.substr(i + 1, j - i - 1);
        while (d.size() > 1 && d[0] == '0') d.erase(0, 1);
        out.insert(std::string(1, l[i]) + d);
    }
    return out;
}
/** Độ giống để ghép file cùng cỡ: tên + thưởng khi cùng vai trò (vd kf10udo-p1.p1 ↔ kf10-p1uo.bin, không ghép nhầm với c7). */
int pairScore(const std::string& a, const std::string& b) {
    int s = similarity(a, b);
    auto ra = roles(a), rb = roles(b);
    for (auto& r : ra) if (rb.count(r)) return s + 5;
    return s;
}

Result evaluate(const IGame& g, const std::vector<Entry>& ents, const Avail& parent, const Avail& base) {
    std::vector<bool> used(ents.size(), false);
    std::vector<int> pickIdx(g.roms.size(), -1);
    std::vector<Pick> picks(g.roms.size());
    std::vector<bool> have(g.roms.size(), false);
    std::vector<size_t> needed;
    for (size_t i = 0; i < g.roms.size(); ++i) if (g.roms[i].len > 0 && !(g.roms[i].type & NODUMP)) needed.push_back(i);
    auto set = [&](size_t i, How h, int e) { picks[i] = {g.roms[i], h, e}; have[i] = true; if (e >= 0) used[e] = true; };
    auto pairBySize = [&](int minSim) {
        struct T { int sim; size_t i; int e; };
        std::vector<T> pairs;
        for (size_t i : needed) if (!have[i])
            for (size_t e = 0; e < ents.size(); ++e) if (!used[e] && ents[e].len == g.roms[i].len) {
                int s = similarity(ents[e].name, g.roms[i].name);
                if (s >= minSim) pairs.push_back({pairScore(ents[e].name, g.roms[i].name), i, (int)e});
            }
        std::stable_sort(pairs.begin(), pairs.end(), [&](const T& a, const T& b) {
            if (a.sim != b.sim) return a.sim > b.sim;
            if (a.i != b.i) return a.i < b.i;
            return lower(ents[a.e].name) < lower(ents[b.e].name);
        });
        for (auto& p : pairs) if (!have[p.i] && !used[p.e]) set(p.i, SIZE, p.e);
    };
    // 1) trùng CRC (một file có thể dùng cho nhiều vị trí)
    for (size_t i : needed) for (size_t e = 0; e < ents.size(); ++e) if (ents[e].crc == g.roms[i].crc) { set(i, CRC, (int)e); break; }
    // 2) trùng tên
    for (size_t i : needed) if (!have[i]) for (size_t e = 0; e < ents.size(); ++e) if (!used[e] && lower(ents[e].name) == lower(g.roms[i].name)) { set(i, NAME, (int)e); break; }
    // 3) cùng cỡ, tên khá giống
    pairBySize(3);
    // 4) từ zip gốc
    for (size_t i : needed) if (!have[i]) {
        if (parent.has(g.roms[i])) set(i, PARENT, -1);
        else if (base.has(g.roms[i])) set(i, BASE, -1);
    }
    // 5) cùng cỡ là được
    pairBySize(0);
    // 6) trùng tên khác cỡ
    for (size_t i : needed) if (!have[i]) for (size_t e = 0; e < ents.size(); ++e) if (!used[e] && stem(ents[e].name) == stem(g.roms[i].name)) { set(i, NAME, (int)e); break; }
    for (size_t i : needed) if (!have[i]) set(i, MISSING, -1);
    Result r;
    r.game = &g;
    for (size_t i : needed) r.picks.push_back(picks[i]);
    for (size_t e = 0; e < ents.size(); ++e) if (!used[e]) r.unused.push_back((int)e);
    int miss = r.missingRequired(), score = 0, sizeDiff = 0;
    for (auto& p : r.picks) {
        switch (p.how) {
            case CRC: score += 6; break;
            case NAME: score += 4; break;
            case PARENT: case BASE: score += 3; break;
            case SIZE: score += similarity(ents[p.entry].name, p.rom.name) >= 3 ? 3 : 1; break;
            default: break;
        }
        if (p.entry >= 0 && ents[p.entry].len != p.rom.len) ++sizeDiff;
    }
    r.score = score - miss * 12 - (int)r.unused.size() * 2 - sizeDiff * 2;
    for (auto& p : r.picks) if (p.how == BASE) { r.base = g.name; break; }
    return r;
}

bool exactMatch(const Result& r) {
    if (r.extended || !r.unused.empty() || r.picks.empty()) return false;
    for (auto& p : r.picks) if (!(p.how == CRC || (p.how == MISSING && (p.rom.type & OPT)))) return false;
    return true;
}

int boardNo(const std::string& name) {
    static const std::regex re("(\\d+)[a-z]*\\.\\d+[a-z]+$", std::regex::icase);
    std::smatch m;
    return std::regex_search(name, m, re) ? atoi(m[1].str().c_str()) : -1;
}

/** Bản hack nới rộng chương trình (vd dinoz: thêm 20a/19a/18a). */
bool extendProgram(const Result& r, const std::vector<Entry>& ents, Result& out) {
    if (r.unused.empty() || r.missingRequired() || !r.base.empty()) return false;
    for (auto& p : r.picks) if (!(p.how == CRC || p.how == PARENT || p.how == MISSING || (p.rom.type & OPT))) return false;
    if (r.game->roms.empty()) return false;
    uint32_t t = r.game->roms[0].type;
    std::vector<const Pick*> prog;
    for (auto& p : r.picks) if (p.rom.type == t) prog.push_back(&p);
    if (prog.empty()) return false;
    long long len = prog[0]->rom.len;
    if (len < 0x10000) return false;
    std::vector<int> progNo;
    for (auto* p : prog) { if (p->rom.len != len) return false; int n = boardNo(p->rom.name); if (n < 0) return false; progNo.push_back(n); }
    std::set<int> pset(progNo.begin(), progNo.end());
    if (pset.size() != progNo.size()) return false;
    int low = *pset.begin();
    std::map<int, int> repl, ex;
    for (int e : r.unused) {
        if (ents[e].len != len) return false;
        int n = boardNo(ents[e].name);
        if (n < 0) return false;
        auto& m = pset.count(n) ? repl : (n < low ? ex : repl);
        if (!pset.count(n) && n >= low) return false;
        if (m.count(n)) return false;
        m[n] = e;
    }
    if (ex.empty()) return false;
    for (int k = low - (int)ex.size(); k < low; ++k) if (!ex.count(k)) return false;
    int lastProg = -1;
    for (size_t i = 0; i < r.picks.size(); ++i) if (r.picks[i].rom.type == t) lastProg = (int)i;
    out = r;
    out.picks.clear();
    out.unused.clear();
    for (size_t i = 0; i < r.picks.size(); ++i) {
        const Pick& p = r.picks[i];
        int n = p.rom.type == t ? boardNo(p.rom.name) : -1;
        if (n >= 0 && repl.count(n)) out.picks.push_back({p.rom, SIZE, repl[n]});
        else out.picks.push_back(p);
        if ((int)i == lastProg)
            for (auto it = ex.rbegin(); it != ex.rend(); ++it) {
                const Entry& x = ents[it->second];
                out.picks.push_back({IRom{x.name, x.len, x.crc, t}, CRC, it->second});
            }
    }
    out.score = r.score + (int)r.unused.size() * 2 + (int)ex.size() * 6;
    out.extended = true;
    return true;
}

std::vector<Result> candidatesFor(const std::string& dir, const std::string& set, const std::vector<Entry>& ents, int limit) {
    std::vector<Result> res;
    if (ents.empty() || !loadIndex()) return res;
    std::map<std::string, int> votes;
    for (auto& e : ents) {
        if (e.len < 4096) continue;   // PAL/PLD nhỏ dùng chung: không tính
        bool hit = false;
        auto c = g_byCrc.find(e.crc);
        if (c != g_byCrc.end()) for (auto* g : c->second) { votes[g->name] += 3; hit = true; }
        auto nm = g_byName.find(lower(e.name));
        if (nm != g_byName.end()) for (auto* g : nm->second) { votes[g->name] += 1; hit = true; }
        if (!hit) {
            auto sz = g_bySize.find(e.len);
            if (sz == g_bySize.end()) continue;
            std::map<std::string, int> top;
            for (auto& [g, r] : sz->second) { int s = similarity(e.name, r->name); if (s >= 5) top[g->name] = std::max(top[g->name], s); }
            int mx = 0;
            for (auto& [k, v] : top) mx = std::max(mx, v);
            if (mx) for (auto& [k, v] : top) if (v == mx) votes[k] += 2;
        }
    }
    bool known = g_games.count(set) > 0;
    if (known) votes[set] += 1000;
    if (votes.empty()) return res;
    // cả "họ" game của 5 driver nhiều phiếu nhất
    std::vector<std::pair<std::string, int>> vs(votes.begin(), votes.end());
    std::stable_sort(vs.begin(), vs.end(), [](auto& a, auto& b) { return a.second > b.second; });
    std::map<std::string, std::vector<const IGame*>> fam;
    for (auto& [k, g] : g_games) fam[g.parent.empty() ? g.name : g.parent].push_back(&g);
    for (size_t i = 0; i < vs.size() && i < 5; ++i) {
        auto it = g_games.find(vs[i].first);
        if (it == g_games.end()) continue;
        for (auto* g : fam[it->second.parent.empty() ? it->second.name : it->second.parent]) if (!votes.count(g->name)) votes[g->name] = vs[i].second - 1;
    }
    vs.assign(votes.begin(), votes.end());
    std::stable_sort(vs.begin(), vs.end(), [](auto& a, auto& b) { return a.second > b.second; });
    if (vs.size() > 80) vs.resize(80);
    std::map<std::string, Avail> cache;
    auto av = [&](const std::string& n) -> const Avail& {
        static const Avail none;
        if (n.empty() || lower(n) == lower(set)) return none;
        auto it = cache.find(n);
        if (it != cache.end()) return it->second;
        return cache[n] = availIn(dir, n);
    };
    std::vector<Result> all;
    for (auto& v : vs) {
        auto it = g_games.find(v.first);
        if (it == g_games.end()) continue;
        Result r = evaluate(it->second, ents, av(it->second.parent), av(it->second.name));
        Result x;
        bool hasX = extendProgram(r, ents, x);
        all.push_back(r);
        if (hasX) all.push_back(x);
    }
    // phải khớp ít nhất 1 file thật (>= 64KB)
    std::vector<Result> f;
    for (auto& r : all) {
        bool real = lower(r.game->name) == lower(set);
        for (auto& p : r.picks) if ((p.how == CRC || p.how == PARENT || p.how == BASE) && p.rom.len >= 0x10000) real = true;
        if (real) f.push_back(r);
    }
    std::stable_sort(f.begin(), f.end(), [](const Result& a, const Result& b) {
        if (a.missingRequired() != b.missingRequired()) return a.missingRequired() < b.missingRequired();
        return a.score > b.score;
    });
    if (!known) {
        std::vector<Result> ex, rest;
        for (auto& r : f) (exactMatch(r) || r.extended ? ex : rest).push_back(r);
        if (!ex.empty()) { f = ex; f.insert(f.end(), rest.begin(), rest.end()); }
    }
    // đa dạng: mỗi cách ghép file có ít nhất 1 đại diện
    auto sig = [&](const Result& r) {
        std::vector<std::string> v;
        for (auto& p : r.picks) if (p.how == NAME || p.how == SIZE) v.push_back((p.entry >= 0 ? ents[p.entry].name : "") + ":" + std::to_string(p.rom.len));
        std::sort(v.begin(), v.end());
        std::string s;
        for (auto& x : v) s += x + "|";
        return s + "#" + std::to_string(r.missingRequired()) + (exactMatch(r) ? "#exact" : "") + (r.extended ? "#ext" : "");
    };
    std::set<std::string> seen;
    std::vector<Result> first, second;
    for (auto& r : f) (seen.insert(sig(r)).second ? first : second).push_back(r);
    if ((int)first.size() > limit) { second.insert(second.begin(), first.begin() + limit, first.end()); first.resize(limit); }
    first.insert(first.end(), second.begin(), second.end());
    if ((int)first.size() > limit) first.resize(limit);
    std::stable_sort(first.begin(), first.end(), [&](const Result& a, const Result& b) {
        int ka = (!known && (exactMatch(a) || a.extended)) ? 0 : 1, kb = (!known && (exactMatch(b) || b.extended)) ? 0 : 1;
        if (ka != kb) return ka < kb;
        if (a.missingRequired() != b.missingRequired()) return a.missingRequired() < b.missingRequired();
        return a.score > b.score;
    });
    return first;
}

std::string idxLine() { return "//#idx " + g_stamp; }

std::string render(const Result& r, const std::vector<Entry>& ents, const std::string& set) {
    const IGame& g = *r.game;
    std::string s;
    s += "// Tự tạo bởi FBA Online: so khớp " + set + ".zip với driver FBNeo \"" + g.name + "\"\n";
    s += "// Xoá file này để app nhận dạng lại. Có thể sửa tay nếu cần.\n";
    s += std::string(AUTO_VER) + "\n" + idxLine() + "\n";
    s += "//! Dựa trên: " + g.name + " — " + g.full + "\n";
    s += "//! Khớp CRC " + std::to_string(r.count(CRC)) + ", khớp tên " + std::to_string(r.count(NAME)) + ", theo kích thước " + std::to_string(r.count(SIZE)) +
         ", lấy từ zip gốc " + std::to_string(r.count(PARENT) + r.count(BASE)) + "\n";
    if (!r.base.empty()) s += "//@base: " + r.base + "\n//! Cần " + r.base + ".zip (app tự gộp vào bộ nhớ tạm khi chạy)\n";
    std::string changed, sizeCh, unused;
    for (auto& p : r.picks) {
        if ((p.how == NAME || p.how == SIZE) && p.entry >= 0) changed += (changed.empty() ? "" : ", ") + ents[p.entry].name + "→" + p.rom.name;
        if (p.entry >= 0 && ents[p.entry].len != p.rom.len) sizeCh += (sizeCh.empty() ? "" : ", ") + ents[p.entry].name;
    }
    for (int e : r.unused) unused += (unused.empty() ? "" : ", ") + ents[e].name;
    if (!changed.empty()) s += "//! File đã bị sửa (hack): " + changed + "\n";
    if (!sizeCh.empty()) s += "//! Cảnh báo: khác kích thước gốc: " + sizeCh + "\n";
    if (!unused.empty()) s += "//! File không dùng: " + unused + "\n";
    s += "ZipName: " + set + "\nDrvName: " + g.name + "\n";
    std::string full = lower(set) == lower(g.name) ? g.full + " (bản sửa)" : set + " (hack của " + g.full + ")";
    std::replace(full.begin(), full.end(), '"', '\'');
    s += "FullName: \"" + full + "\"\n";
    for (auto& p : r.picks) {
        const Entry* e = p.entry >= 0 ? &ents[p.entry] : nullptr;
        std::string name = e ? e->name : p.rom.name;
        name.erase(std::remove(name.begin(), name.end(), '"'), name.end());
        char b[96];
        snprintf(b, sizeof b, "\", 0x%llx, 0x%08x, 0x%x\n", e ? e->len : p.rom.len, e ? e->crc : p.rom.crc, p.rom.type);
        s += "\"" + name + b;
    }
    return s;
}

std::vector<std::string> head(const std::string& f) {
    std::vector<std::string> h;
    auto l = split(readFile(f), '\n');
    for (size_t i = 0; i < l.size() && i < 8; ++i) h.push_back(trim(l[i]));
    return h;
}
bool has(const std::vector<std::string>& h, const std::string& s) { return std::find(h.begin(), h.end(), s) != h.end(); }
std::string autoFile(const std::string& dir, const std::string& set) { return joinPath(joinPath(dir, AUTO_DIR), set + ".dat"); }
}  // namespace

bool exactDriver(const std::string& dir, const std::string& set, const std::string& drv) {
    std::lock_guard<std::mutex> lk(g_mu);
    std::string zip = zipOf(dir, set);
    if (zip.empty() || !loadIndex()) return false;
    auto ents = entries(zip);
    for (auto& r : candidatesFor(dir, set, ents, 4)) {
        if (r.game->name != drv) continue;
        return r.base.empty() && !r.extended && !r.missingRequired() && r.unused.empty() && r.count(NAME) + r.count(SIZE) + r.count(BASE) == 0;
    }
    return false;
}

// ---------------------------------------------------------------- tách / ghép ROM (RomRepack)
namespace {
const long long MAX_ENTRY = 96LL << 20;

int numOf(const std::string& n) {
    std::string s = n.substr(n.find_last_of('/') + 1);
    s = s.substr(0, s.rfind('.'));
    int last = -1;
    for (size_t i = 0; i < s.size();) {
        if (isdigit((unsigned char)s[i])) { size_t j = i; while (j < s.size() && isdigit((unsigned char)s[j])) ++j; last = atoi(s.substr(i, j - i).c_str()); i = j; }
        else ++i;
    }
    return last;
}

bool vectorsOk(const std::string& b, long long len) {
    if (b.size() < 8) return false;
    auto u = [&](int i) { return (long long)(uint8_t)b[i]; };
    auto ok = [&](long long sp, long long pc) { return (sp & 1) == 0 && sp >= len && (pc & 1) == 0 && pc >= 0x100 && pc < len; };
    return ok((u(1) << 24) | (u(0) << 16) | (u(3) << 8) | u(2), (u(5) << 24) | (u(4) << 16) | (u(7) << 8) | u(6)) ||
           ok((u(0) << 24) | (u(1) << 16) | (u(2) << 8) | u(3), (u(4) << 24) | (u(5) << 16) | (u(6) << 8) | u(7));
}

bool cpsBoardMismatch(const std::string& drv, const std::string& prog) {
    if (drv != "dinoh" && drv != "dinohc" && drv != "dinot" && drv != "dinohunt") return false;
    auto has = [&](uint32_t a) {
        char p[4] = {(char)(a >> 16), (char)(a >> 24), (char)a, (char)(a >> 8)};
        for (size_t i = 0; i + 4 <= prog.size(); i += 2) if (memcmp(prog.data() + i, p, 4) == 0) return true;
        return false;
    };
    return has(0x80014a) && !has(0x800166);
}

const std::string* dataOf(const std::vector<std::pair<std::string, std::string>>& all, const Entry& e) {
    for (auto& f : all) if (f.first == e.name && (long long)f.second.size() == e.len) return &f.second;
    return nullptr;
}

/** ROM gộp nhiều file (vd ssvx_p1.rom = 270-p1x.p1 + 270-p2x.sp2): cắt thành đúng từng ROM của driver. */
bool buildSplit(const std::vector<Result>& cands, const std::vector<Entry>& ents, const std::vector<std::pair<std::string, std::string>>& all,
                const std::string& outZip, std::string& drv) {
    for (auto& r : cands) {
        std::vector<IRom> missing;
        for (auto& p : r.picks) if (p.how == MISSING && !(p.rom.type & OPT)) missing.push_back(p.rom);
        if (missing.empty() || r.unused.empty()) continue;
        bool fuzzy = false;
        for (auto& p : r.picks) if (p.how == SIZE || p.how == NAME || p.how == BASE) fuzzy = true;
        if (fuzzy) continue;
        long long minLen = missing[0].len;
        for (auto& m : missing) minLen = std::min(minLen, m.len);
        std::vector<std::pair<IRom, std::string>> pieces;
        std::vector<int> un = r.unused;
        std::stable_sort(un.begin(), un.end(), [&](int a, int b) { return ents[a].len > ents[b].len; });
        for (int ui : un) {
            if (missing.empty()) break;
            const Entry& u = ents[ui];
            if (u.len < minLen || u.len > MAX_ENTRY) continue;
            const std::string* d = dataOf(all, u);
            if (!d) continue;
            size_t off = 0;
            while (off < d->size() && !missing.empty()) {
                auto it = std::find_if(missing.begin(), missing.end(), [&](const IRom& m) {
                    return (size_t)m.len <= d->size() - off && crc32Update(0, d->data() + off, (size_t)m.len) == m.crc;
                });
                if (it == missing.end()) break;
                pieces.push_back({*it, d->substr(off, (size_t)it->len)});
                off += (size_t)it->len;
                missing.erase(it);
            }
        }
        if (!missing.empty() || pieces.empty()) continue;
        std::vector<std::pair<std::string, std::string>> out;
        std::set<std::string> used;
        for (auto& p : r.picks) {
            if (p.how != CRC || p.entry < 0) continue;
            const std::string* d = dataOf(all, ents[p.entry]);
            if (!d || !used.insert(lower(p.rom.name)).second) continue;
            out.push_back({p.rom.name, *d});
        }
        for (auto& pc : pieces) if (used.insert(lower(pc.first.name)).second) out.push_back({pc.first.name, pc.second});
        if (!zipWriteStored(outZip, out)) return false;
        drv = r.game->name;
        return true;
    }
    return false;
}

/** Bản hack chia chương trình thành nhiều file nhỏ (vd dinosyn2026v2: 20/21/22/23.rom): ghép thành 1 file theo đúng thứ tự địa chỉ. */
bool mergeProgram(const std::vector<Result>& cands, std::vector<Entry> ents, const std::vector<std::pair<std::string, std::string>>& all,
                  const std::string& outZip, const std::string& set, std::string& drv, std::string& dat) {
    if (cands.empty()) return false;
    const Result& best = cands[0];
    auto fuzzyAny = [](const Result& r) { for (auto& p : r.picks) if (p.how == SIZE || p.how == NAME || p.how == BASE) return true; return false; };
    if (!best.missingRequired() && !fuzzyAny(best) && best.unused.empty()) return false;
    bool sn = false;
    for (auto& p : best.picks) if (p.how == SIZE || p.how == NAME) sn = true;
    if (!sn) return false;
    struct Plan { const Result* r; int miss; std::vector<int> parts; };
    std::vector<Plan> plans;
    for (auto& r : cands) {
        if (r.missingRequired() != 1 || fuzzyAny(r)) continue;
        int mi = -1;
        for (size_t i = 0; i < r.picks.size(); ++i) if (r.picks[i].how == MISSING && !(r.picks[i].rom.type & OPT)) mi = (int)i;
        long long len = r.picks[mi].rom.len;
        if (len < 0x100000 || len > MAX_ENTRY) continue;
        std::map<long long, std::vector<int>> groups;
        for (int e : r.unused) if (numOf(ents[e].name) >= 0) groups[ents[e].len].push_back(e);
        for (auto& [l, g] : groups) if (g.size() >= 2 && (long long)g.size() * l == len) { plans.push_back({&r, mi, g}); break; }
    }
    if (plans.empty()) return false;
    const Plan* plan = &plans[0];
    for (auto& p : plans) {
        int a = similarity(set, p.r->game->name), b = similarity(set, plan->r->game->name);
        if (a > b || (a == b && p.r->score > plan->r->score)) plan = &p;
    }
    std::map<int, const std::string*> chunks;
    for (int e : plan->parts) { const std::string* d = dataOf(all, ents[e]); if (!d) return false; chunks[e] = d; }
    std::vector<int> desc = plan->parts;
    std::stable_sort(desc.begin(), desc.end(), [&](int a, int b) { return numOf(ents[a].name) > numOf(ents[b].name); });
    std::vector<int> asc(desc.rbegin(), desc.rend());
    const IRom& missRom = plan->r->picks[plan->miss].rom;
    const std::vector<int>* order = nullptr;
    if (vectorsOk(*chunks[desc[0]], missRom.len)) order = &desc;
    else if (vectorsOk(*chunks[asc[0]], missRom.len)) order = &asc;
    if (!order) return false;
    std::string data;
    for (int e : *order) data += *chunks[e];
    if (similarity(set, plan->r->game->name) <= similarity(set, best.game->name) && !cpsBoardMismatch(best.game->name, data)) return false;
    uint32_t crc = crc32Update(0, data.data(), data.size());
    std::vector<std::pair<std::string, std::string>> out;
    std::set<std::string> used;
    Result res = *plan->r;
    res.unused.clear(); res.base.clear(); res.extended = false;
    ents.push_back({missRom.name, (long long)data.size(), crc});
    int mergedIdx = (int)ents.size() - 1;
    for (size_t i = 0; i < res.picks.size(); ++i) {
        if ((int)i == plan->miss) { res.picks[i] = {missRom, NAME, mergedIdx}; continue; }
        auto& p = res.picks[i];
        if (p.entry < 0) continue;
        const std::string* d = dataOf(all, ents[p.entry]);
        if (!d || !used.insert(lower(ents[p.entry].name)).second) continue;
        out.push_back({ents[p.entry].name, *d});
    }
    out.push_back({missRom.name, data});
    if (!zipWriteStored(outZip, out)) return false;
    std::string names;
    for (int e : *order) names += (names.empty() ? "" : "+") + ents[e].name;
    dat = "//@merge\n//! Ghép " + names + " → " + missRom.name + "\n" + render(res, ents, set);
    drv = plan->r->game->name;
    return true;
}
}  // namespace

bool repack(const std::string& dir, const std::string& set, const std::string& cacheDir, Repacked& out) {
    std::lock_guard<std::mutex> lk(g_mu);
    std::string zip = zipOf(dir, set);
    if (zip.empty()) return false;
    std::string s = lower(set);
    makeDirs(cacheDir);
    std::string stamp = std::to_string(fileSize(zip)) + "_" + std::to_string(fileMtime(zip)) + "_2";
    std::string none = joinPath(cacheDir, s + ".none"), meta = joinPath(cacheDir, s + ".drv"), oz = joinPath(cacheDir, s + ".zip"), rd = joinPath(cacheDir, s + ".rd");
    if (readFile(none) == stamp) return false;
    {
        auto l = split(readFile(meta), '\n');
        if (l.size() >= 2 && l[0] == stamp && fileExists(oz)) {
            out.drv = l[1]; out.zip = oz; out.dat = l.size() >= 3 && l[2] == "merge" ? readFile(rd) : "";
            return true;
        }
    }
    if (!loadIndex()) return false;
    auto ents = entries(zip);
    bool ok = false;
    std::string drv, dat;
    auto c4 = candidatesFor(dir, set, ents, 4);
    bool worth = false;   // chỉ đọc cả zip khi có khả năng tách / ghép
    for (auto& r : c4) if (r.missingRequired() && !r.unused.empty()) worth = true;
    std::vector<Result> c60;
    if (!worth) {
        c60 = candidatesFor(dir, set, ents, 60);
        for (auto& r : c60) if (r.missingRequired() == 1) worth = true;
    }
    if (worth) {
        std::vector<std::pair<std::string, std::string>> all;
        if (zipReadAll(zip, all)) {
            ok = buildSplit(c4, ents, all, oz, drv);
            if (!ok) {
                if (c60.empty()) c60 = candidatesFor(dir, set, ents, 60);
                ok = mergeProgram(c60, ents, all, oz, set, drv, dat);
            }
        }
    }
    if (!ok) { writeFile(none, stamp); removeTree(meta); removeTree(oz); removeTree(rd); return false; }
    if (!dat.empty()) writeFile(rd, dat); else removeTree(rd);
    writeFile(meta, stamp + "\n" + drv + (dat.empty() ? "" : "\nmerge"));
    removeTree(none);
    // chỉ giữ vài zip đã tách gần đây nhất
    std::vector<std::string> zs;
    for (auto& n : listDir(cacheDir)) if (endsWithI(n, ".zip")) zs.push_back(n);
    std::sort(zs.begin(), zs.end(), [&](const std::string& a, const std::string& b) { return fileMtime(joinPath(cacheDir, a)) > fileMtime(joinPath(cacheDir, b)); });
    for (size_t i = 4; i < zs.size(); ++i) { removeTree(joinPath(cacheDir, zs[i])); removeTree(joinPath(cacheDir, zs[i].substr(0, zs[i].size() - 4) + ".drv")); }
    out.drv = drv; out.zip = oz; out.dat = dat;
    return true;
}

void setIndexFiles(const std::string& patchIndex, const std::string& bundledIndex) {
    std::lock_guard<std::mutex> lk(g_mu);
    g_patchIdx = patchIndex; g_bundledIdx = bundledIndex;
}

std::string ensureAuto(const std::string& dir, const std::string& set, std::string& err) {
    std::lock_guard<std::mutex> lk(g_mu);
    std::string zip = zipOf(dir, set);
    if (zip.empty()) { err = "Không tìm thấy " + set + ".zip"; return ""; }
    std::string out = autoFile(dir, set);
    auto h = head(out);
    if (has(h, PINNED)) return readFile(out);
    if (!loadIndex()) { err = "Thiếu dữ liệu nhận dạng ROM (data/romindex.bin)"; return ""; }
    if (fileExists(out) && fileMtime(out) >= fileMtime(zip) && has(h, AUTO_VER) && has(h, idxLine())) return readFile(out);
    auto ents = entries(zip);
    auto cands = candidatesFor(dir, set, ents, 1);
    if (cands.empty()) {
        removeTree(out);
        err = "Không tìm thấy game FBNeo nào có file ROM giống \"" + set + ".zip\". Có thể game này thuộc phần cứng FBNeo chưa hỗ trợ.";
        return "";
    }
    const Result& r = cands[0];
    int good = r.count(CRC) + r.count(NAME) + r.count(PARENT) + r.count(BASE);
    for (auto& p : r.picks) if (p.how == SIZE && similarity(ents[p.entry].name, p.rom.name) >= 3) ++good;
    if (r.missingRequired() || good == 0) {
        removeTree(out);
        std::string miss;
        for (auto& p : r.picks) if (p.how == MISSING && !(p.rom.type & OPT)) miss += (miss.empty() ? "" : ", ") + p.rom.name;
        std::string par = r.game->parent.empty() ? r.game->name : r.game->parent;
        err = "Giống nhất là \"" + r.game->name + "\" (" + r.game->full + ") nhưng thiếu file: " + miss +
              "\nNếu đây là bản sửa của \"" + par + "\", hãy chép " + par + ".zip vào thư mục game rồi mở lại.";
        return "";
    }
    std::string text = render(r, ents, set);
    makeDirs(joinPath(dir, AUTO_DIR));
    writeFile(out, text);
    return text;
}

std::string ensureKnownHack(const std::string& dir, const std::string& set) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!loadIndex()) return "";
    auto it = g_games.find(set);
    std::string zip = zipOf(dir, set);
    if (it == g_games.end() || zip.empty()) return "";
    Avail parent = availIn(dir, it->second.parent);
    auto ents = entries(zip);
    Result r = evaluate(it->second, ents, parent, Avail{});
    bool modified = false;
    for (auto& p : r.picks) if (p.how == NAME || p.how == SIZE || (p.how == PARENT && !parent.crcs.count(p.rom.crc))) modified = true;
    if (!modified || r.missingRequired()) return "";
    std::string text = render(r, ents, set);
    makeDirs(joinPath(dir, AUTO_DIR));
    writeFile(autoFile(dir, set), text);
    return text;
}

std::vector<Candidate> candidates(const std::string& dir, const std::string& set, int limit) {
    std::lock_guard<std::mutex> lk(g_mu);
    std::vector<Candidate> out;
    std::string zip = zipOf(dir, set);
    if (zip.empty()) return out;
    auto ents = entries(zip);
    for (auto& r : candidatesFor(dir, set, ents, limit)) {
        Candidate c;
        c.drv = r.game->name; c.full = r.game->full; c.dat = render(r, ents, set);
        c.missing = r.missingRequired(); c.crc = r.count(CRC); c.changed = r.count(NAME) + r.count(SIZE); c.fromParent = r.count(PARENT) + r.count(BASE);
        out.push_back(c);
    }
    return out;
}

void pin(const std::string& dir, const std::string& set, const std::string& dat) {
    std::string t = dat;
    size_t p = t.find(AUTO_VER);
    if (p != std::string::npos) t.insert(p + strlen(AUTO_VER), std::string("\n") + PINNED);
    makeDirs(joinPath(dir, AUTO_DIR));
    writeFile(autoFile(dir, set), t);
}

void unpin(const std::string& dir, const std::string& set) { removeTree(autoFile(dir, set)); }

std::string pinnedDriver(const std::string& dir, const std::string& set) {
    std::string f = autoFile(dir, set);
    if (!has(head(f), PINNED)) return "";
    for (auto& l : split(readFile(f), '\n')) if (startsWith(l, "DrvName:")) return trim(l.substr(8));
    return "";
}

}  // namespace RomMatch
}  // namespace fba
