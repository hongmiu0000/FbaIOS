// RomData cho zip bản hack / đổi tên (giống Library.romDataFile + RomDataConv bên Android):
//   <thư mục ROM>/.romdata/<set>.dat, romdata/<set>.dat  (người dùng chép vào)
//   bản vá tải ngầm (patch/romdata/<set>.dat, chỉ khi zip có đủ file)
//   file .dat kiểu app cũ nằm sẵn trong zip
// Định dạng app cũ (System / RomName / [Program]…) được chuyển sang định dạng FBNeo (PGM, CPS1, CPS1 QSound).
#pragma once
#include <string>

namespace fba {

class GameDb;
class Patches;

/** Driver chỉ có trong lõi tự build (kovytzy3, kovpluststd78...; thêm bằng patch/coredrivers.txt): nạp thẳng zip theo tên driver, không tự nhận dạng. */
bool isCoreOnlyDriver(const std::string& set, const Patches* patches);

/** Nội dung RomData chuẩn FBNeo (đã ép ZipName = set). "" = không có (err khác rỗng nếu có file nhưng lỗi). */
std::string findRomData(const std::string& romDir, const std::string& set, const GameDb& db, Patches* patches, std::string& err, bool* autoOrPatch = nullptr);

}  // namespace fba
