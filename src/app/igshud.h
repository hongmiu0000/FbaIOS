// Hồ sơ trợ lý HUD (máu địch, sát thương, vật phẩm) cho game IGW / IGS — port từ IgsHudCatalog.kt bên Android.
#pragma once
#include <string>
#include <vector>

namespace fba {
namespace IgsHud {

enum {
    PROF_NONE = 0, PROF_KOV_YTZY = 1, PROF_KOV_SHP = 2, PROF_KOV_SH = 3, PROF_KOV_PLUS = 4,
    PROF_KOV2 = 5, PROF_ORLEGEND = 6, PROF_OLDS100 = 7, PROF_OLDS103 = 8, PROF_OLDSPLUS = 9,
    PROF_KOV_SHP_289 = 10,
};

/** Hồ sơ HUD cho một game (0 = game không hỗ trợ, chạy bình thường). */
int profileFor(const std::string& set, const std::string& parent);
/** Hồ sơ này có đọc được kho đồ không. */
bool supportsItems(int profile);
/** Thư mục icon vật phẩm, theo thứ tự ưu tiên (data/igs_items/<thư mục>/<id>.png). */
std::vector<std::string> itemFolders(int profile, const std::string& gameSet);
/** Tên vật phẩm hiển thị. */
std::string itemName(int profile, int id);

}  // namespace IgsHud
}  // namespace fba
