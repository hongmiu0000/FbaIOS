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

struct RomEntry { std::string set, title, file; bool known = false; bool pak = false; };
/** Quét thư mục ROM: mọi file .zip (bỏ BIOS thường gặp) + game OpenBOR .pak (bản iOS). */
std::vector<RomEntry> scanRoms(const std::string& dir, const GameDb& db);

}  // namespace fba
