#include "gamedb.h"
#include "util.h"

#include <algorithm>
#include <set>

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

std::vector<RomEntry> scanRoms(const std::string& dir, const GameDb& db) {
    static const std::set<std::string> bios = {"neogeo", "pgm", "qsound", "decocass", "isgsm", "midssio", "nmk004", "ym2608",
                                               "cchip", "bubsys", "skns", "namcoc69", "namcoc70", "namcoc75", "neocdz", "spec128"};
    std::vector<RomEntry> out;
    for (auto& n : listDir(dir)) {
#ifdef FBA_IOS
        if (endsWithI(n, ".pak")) {   // OpenBOR (lõi AnyBOR): nạp thẳng file .pak
            RomEntry e;
            e.set = e.title = stemOf(n);
            e.file = joinPath(dir, n);
            e.known = e.pak = true;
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
        e.known = g != nullptr;
        e.title = g ? g->title : e.set;
        out.push_back(e);
    }
    std::sort(out.begin(), out.end(), [](const RomEntry& a, const RomEntry& b) { return lower(a.title) < lower(b.title); });
    return out;
}

}  // namespace fba
