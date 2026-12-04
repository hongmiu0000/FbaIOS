// Danh sách game của FBNeo (data/games.tsv, chép từ assets bản Android): tên đầy đủ, game gốc, phần cứng.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace fba {

struct GameMeta { std::string name, title, year, company, parent, hardware; };

class GameDb {
public:
    void load(const std::string& tsvPath);
    const GameMeta* get(const std::string& set) const { auto it = m_.find(set); return it == m_.end() ? nullptr : &it->second; }
    bool has(const std::string& set) const { return m_.count(set) > 0; }
    std::string title(const std::string& set) const { auto g = get(set); return g ? g->title : set; }
private:
    std::map<std::string, GameMeta> m_;
};

/** Hệ máy của game (bản iOS): FBNeo / NES (lõi fceumm) / SNES (lõi snes9x) / PS1 (lõi PCSX ReARMed). OpenBOR dùng cờ pak riêng. */
enum RomSys { SYS_ARCADE = 0, SYS_NES = 1, SYS_SNES = 2, SYS_PS1 = 3 };
struct RomEntry {
    std::string set, title, file;
    bool known = false; bool pak = false;
    int sys = SYS_ARCADE;
    /** Zip chứa 1 ROM NES / SNES: tên file ROM bên trong (giải nén ra bộ nhớ đệm lúc chơi). */
    std::string inner;
    /** Chỉ chơi một mình (OpenBOR, NES, SNES): không tạo phòng online. */
    bool solo() const { return pak || sys != SYS_ARCADE; }
};
/** Đuôi file ROM => hệ máy (NES / SNES / đĩa PS1), không phải thì SYS_ARCADE. */
int consoleSysOf(const std::string& fileName);
/** Quét thư mục ROM: mọi file .zip (bỏ BIOS thường gặp) + game OpenBOR .pak + ROM NES / SNES (bản iOS). */
std::vector<RomEntry> scanRoms(const std::string& dir, const GameDb& db);

}  // namespace fba
