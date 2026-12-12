// Danh sách game của FBNeo (data/games.tsv, chép từ assets bản Android): tên đầy đủ, game gốc, phần cứng.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "fbao.h"

namespace fba {

struct GameMeta { std::string name, title, year, company, parent, hardware; };

class GameDb {
public:
    void load(const std::string& tsvPath);
    const GameMeta* get(const std::string& set) const { auto it = m_.find(set); return it == m_.end() ? nullptr : &it->second; }
    bool has(const std::string& set) const { return m_.count(set) > 0; }
    std::string title(const std::string& set) const { auto g = get(set); if (g) return g->title; std::string f = Fbao::title(set); return f.empty() ? set : f; }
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
    /** Thư mục chứa file, tính từ thư mục ROM gốc ("" = ngay trong thư mục gốc, "NeoGeo/KOF" = thư mục con). */
    std::string dir;
    long long mtime = 0, size = 0;   // ngày sửa (giây Unix) / dung lượng: để sắp xếp
};
/** Đuôi file ROM => hệ máy (NES / SNES / đĩa PS1), không phải thì SYS_ARCADE. */
int consoleSysOf(const std::string& fileName);
/** Quét thư mục ROM: mọi file .zip (bỏ BIOS thường gặp) + game OpenBOR .pak + ROM NES / SNES (bản iOS). */
std::vector<RomEntry> scanRoms(const std::string& dir, const GameDb& db);
/** Thư mục con do app tạo / dùng riêng (romdata, ips, icon…) và thư mục ẩn: không cho duyệt vào. */
bool isHiddenRomFolder(const std::string& name);
/** Đường dẫn là liên kết tượng trưng (app đặt tạm để chơi game ở thư mục con): không hiện trong danh sách. */
bool isSymlinkPath(const std::string& path);
/**
 * Quét thư mục ROM và mọi thư mục con (trừ thư mục ẩn của app, sâu tối đa 6 cấp): mỗi game có [dir].
 * folders: các thư mục con (tương đối). zipIndex: mọi file .zip nằm trong thư mục con (tên chữ thường -> đường dẫn).
 */
std::vector<RomEntry> scanRomsTree(const std::string& root, const GameDb& db, std::vector<std::string>* folders,
                                   std::map<std::string, std::string>* zipIndex);

}  // namespace fba
