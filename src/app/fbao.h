// Bản FBAO / IGW (Tam quốc chiến kỷ… đổi hệ, giống app Android 2.0.8+): chạy bằng lõi riêng cores/fbao_libretro.dll
// (FBNeo cùng commit + bản vá thường + driver FBAO; bản PC không khoá lõi). Chỉ chơi một mình (giống Android).
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace fba {
namespace Fbao {

/** Driver FBAO + tên hiển thị (giống GameActivity.FBAO_TITLES bên Android). */
inline const std::vector<std::pair<std::string, std::string>>& titles() {
    static const std::vector<std::pair<std::string, std::string>> t = {
        {"kovfbao26", "Tam quốc chiến kỷ bản Vô Song Beta Kín"},
        {"kovfbaob2", "Tam quốc chiến kỷ bản Vô Song Public"},
        {"kovfbaob3", "Tam quốc chiến kỷ bản Bách Luyện Thành Thần beta nội bộ"},
        {"kovfbaob4", "Tam quốc chiến kỷ bản 78 nhân vật, lối chơi mới"},
        {"kovfbaob5", "Thống nhất Trung Nguyên Vô Song"},
        {"kovfbaob6", "Thống nhất Trung Nguyên 5"},
        {"kovfbaob6_vi", "Thống nhất Trung Nguyên 5 (Việt hoá)"},
        {"kovfbaob7", "Thống nhất Trung Nguyên 4"},
        {"kovfbaob8", "Tam quốc chiến kỷ Anh Hùng Lục V:1.09"},
        {"kov2pshjzv", "Tam quốc chiến kỷ 2 - Sương Hàn Cửu Châu (Nội trắc V)"},
        {"kovfbaob9", "Tam quốc chiến kỷ Nhất Thống Trung Nguyên 3 (Kinh điển)"},
    };
    return t;
}

inline std::string lowerAscii(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }

inline bool isSet(const std::string& set) {
    std::string s = lowerAscii(set);
    for (auto& t : titles()) if (t.first == s) return true;
    return false;
}

inline std::string title(const std::string& set) {
    std::string s = lowerAscii(set);
    for (auto& t : titles()) if (t.first == s) return t.second;
    return "";
}

/** Thư mục lưu riêng từng bản (giống GameActivity.loadCoreOnly bên Android). */
inline std::string saveSub(const std::string& set) {
    std::string s = lowerAscii(set);
    if (s == "kovfbaob2") return "fbao-b2-mode0";
    if (s == "kovfbaob3") return "fbao-b3-candidate";
    if (s == "kovfbaob4") return "fbao-b4-candidate";
    if (s == "kovfbaob5") return "fbao-b5-candidate";
    if (s == "kovfbaob6") return "fbao-b6-cn";
    if (s == "kovfbaob6_vi") return "fbao-b6-vi";
    if (s == "kovfbaob7") return "fbao-b7-cn";
    if (s == "kovfbaob8") return "fbao-b8-cn";
    if (s == "kov2pshjzv") return "fbao-shjzv";
    if (s == "kovfbaob9") return "fbao-b9-cn";
    return "";
}

/** Driver riêng có trong lõi nhưng không có trong games.tsv (CORE_ONLY_DRIVERS bên Android). */
inline bool isCoreOnly(const std::string& set) {
    std::string s = lowerAscii(set);
    return s == "kovytzy3" || s == "kovpluststd78" || s == "kovshpdde" || s == "kovytzyxcs32" || s == "kovytzyxcs34" || isSet(s);
}

}  // namespace Fbao
}  // namespace fba
