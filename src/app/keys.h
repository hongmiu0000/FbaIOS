// Phím gộp + macro (giống bản Android): lưu trong fbapc.ini.
//  Phím gộp: 5 ô, mỗi ô = nhiều nút bấm cùng lúc. "combo_<i>" (mọi game) / "combo@<game>_<i>" (riêng game, khi "combo_scope@<game>"=1).
//  Macro: theo "dự án" giống Android: "macro_<game>" (riêng game) hoặc "macro_*" (mọi game), mỗi macro "tên|phím:khung;phím:khung…",
//         các macro nối bằng '^'. Game có dự án riêng thì chỉ dùng dự án đó.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "util.h"

namespace fba {

constexpr int COMBO_SLOTS = 5;
constexpr int MACRO_MAX = 6;

struct MacroStep { uint32_t mask = 0; int frames = 3; };
struct Macro { std::string name; std::vector<MacroStep> steps; int totalFrames() const { int n = 0; for (auto& s : steps) n += s.frames; return n; } };

// ---- phím gộp ----
bool comboPerGame(const Config& c, const std::string& set);
std::vector<uint32_t> loadCombos(const Config& c, const std::string& set);   // theo phạm vi đang dùng
std::vector<uint32_t> loadCombosScope(const Config& c, const std::string& set, bool perGame);
void saveCombos(Config& c, const std::string& set, bool perGame, const std::vector<uint32_t>& v);

// ---- macro ----
std::vector<Macro> parseMacros(const std::string& s);
std::string encodeMacros(const std::vector<Macro>& v);
bool hasMacroProject(const Config& c, const std::string& set);
/** Dự án đang dùng cho game: riêng game nếu có, không thì "*" (mọi game). */
std::string activeMacroProject(const Config& c, const std::string& set);
std::vector<Macro> loadMacros(const Config& c, const std::string& project);
void saveMacros(Config& c, const std::string& project, const std::vector<Macro>& v);
std::vector<std::string> macroProjects(const Config& c);
std::string macroTitle(const Config& c, const std::string& project);
void deleteMacroProject(Config& c, const std::string& project);
std::string stepText(const MacroStep& s);

}  // namespace fba
