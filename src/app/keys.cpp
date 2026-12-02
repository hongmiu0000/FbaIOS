#include "keys.h"
#include "game.h"

#include <algorithm>

namespace fba {

bool comboPerGame(const Config& c, const std::string& set) { return !set.empty() && c.get("combo_scope@" + set) == "1"; }

std::vector<uint32_t> loadCombosScope(const Config& c, const std::string& set, bool perGame) {
    std::vector<uint32_t> v(COMBO_SLOTS, 0);
    for (int i = 0; i < COMBO_SLOTS; ++i)
        v[i] = (uint32_t)strtoul(c.get((perGame ? "combo@" + set + "_" : std::string("combo_")) + std::to_string(i), "0").c_str(), nullptr, 10);
    return v;
}

std::vector<uint32_t> loadCombos(const Config& c, const std::string& set) { return loadCombosScope(c, set, comboPerGame(c, set)); }

void saveCombos(Config& c, const std::string& set, bool perGame, const std::vector<uint32_t>& v) {
    if (perGame && !set.empty()) {
        c.set("combo_scope@" + set, "1");
        for (int i = 0; i < COMBO_SLOTS; ++i) c.set("combo@" + set + "_" + std::to_string(i), std::to_string(i < (int)v.size() ? v[i] : 0));
    } else {
        if (!set.empty()) c.kv.erase("combo_scope@" + set);
        for (int i = 0; i < COMBO_SLOTS; ++i) c.set("combo_" + std::to_string(i), std::to_string(i < (int)v.size() ? v[i] : 0));
    }
    c.save();
}

std::vector<Macro> parseMacros(const std::string& s) {
    std::vector<Macro> out;
    for (auto& line : split(s, '^')) {
        size_t bar = line.find('|');
        if (bar == std::string::npos) continue;
        Macro m;
        m.name = line.substr(0, bar);
        for (auto& st : split(line.substr(bar + 1), ';')) {
            auto p = split(st, ':');
            if (p.size() != 2 || p[0].empty()) continue;
            MacroStep s2;
            s2.mask = (uint32_t)strtoul(p[0].c_str(), nullptr, 10);
            s2.frames = std::max(1, std::min(120, atoi(p[1].c_str())));
            m.steps.push_back(s2);
        }
        if (!m.steps.empty()) out.push_back(m);
    }
    return out;
}

std::string encodeMacros(const std::vector<Macro>& v) {
    std::string s;
    for (auto& m : v) {
        std::string n;
        for (char ch : m.name) n += (ch == '|' || ch == ';' || ch == ':' || ch == '^' || ch == '\n' || ch == '=') ? ' ' : ch;
        if (!s.empty()) s += '^';
        s += trim(n) + "|";
        for (size_t i = 0; i < m.steps.size(); ++i) {
            if (i) s += ';';
            s += std::to_string(m.steps[i].mask) + ":" + std::to_string(m.steps[i].frames);
        }
    }
    return s;
}

bool hasMacroProject(const Config& c, const std::string& set) {
    return c.kv.count("macroTitle_" + set) || !c.get("macro_" + set).empty();
}

std::string activeMacroProject(const Config& c, const std::string& set) { return hasMacroProject(c, set) ? set : "*"; }

std::vector<Macro> loadMacros(const Config& c, const std::string& project) { return parseMacros(c.get("macro_" + project)); }

void saveMacros(Config& c, const std::string& project, const std::vector<Macro>& v) { c.set("macro_" + project, encodeMacros(v)); c.save(); }

std::vector<std::string> macroProjects(const Config& c) {
    std::vector<std::string> out;
    for (auto& [k, v] : c.kv) {
        std::string p;
        if (startsWith(k, "macroTitle_")) p = k.substr(11);
        else if (startsWith(k, "macro_") && !startsWith(k, "macro_key_")) p = k.substr(6);
        else continue;
        if (!p.empty() && std::find(out.begin(), out.end(), p) == out.end() && hasMacroProject(c, p)) out.push_back(p);
    }
    return out;
}

std::string macroTitle(const Config& c, const std::string& p) {
    std::string t = c.get("macroTitle_" + p);
    return !t.empty() ? t : (p == "*" ? "Tất cả game" : p);
}

void deleteMacroProject(Config& c, const std::string& p) { c.kv.erase("macro_" + p); c.kv.erase("macroTitle_" + p); c.save(); }

std::string stepText(const MacroStep& s) {
    static const char* dirs[] = {"", "↑", "↓", "", "←", "↖", "↙", "", "→", "↗", "↘"};
    uint32_t d = s.mask & 0xF;   // UP DOWN LEFT RIGHT
    std::string out = d < 11 ? dirs[d] : "";
    const char* names[] = {"A", "B", "C", "D", "E", "F"};
    for (int i = 0; i < 6; ++i) if (s.mask & (1u << (B_A + i))) { if (!out.empty()) out += "+"; out += names[i]; }
    if (s.mask & (1u << B_START)) { if (!out.empty()) out += "+"; out += "Start"; }
    if (s.mask & (1u << B_COIN)) { if (!out.empty()) out += "+"; out += "Xu"; }
    if (out.empty()) out = "nghỉ";
    return out + "(" + std::to_string(s.frames) + ")";
}

}  // namespace fba
