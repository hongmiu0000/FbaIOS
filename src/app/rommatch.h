// TỰ NHẬN DẠNG ROM LẠ (giống RomMatcher.kt): so các file trong zip với danh sách ROM của mọi driver FBNeo
// (data/romindex.bin, hoặc bản vá patch/romindex.bin), tìm driver giống nhất rồi tự viết RomData
// vào <thư mục ROM>/romdata_auto/<zip>.dat (cùng chỗ, cùng định dạng với app Android).
#pragma once
#include <string>
#include <vector>

namespace fba {

namespace RomMatch {
/** Dữ liệu nhận dạng: file gzip romindex.bin (bản vá trước, rồi bản đi kèm app). */
void setIndexFiles(const std::string& patchIndex, const std::string& bundledIndex);
/**
 * Zip lạ (không phải driver FBNeo): dùng / tạo romdata_auto/<set>.dat. Trả về nội dung RomData, "" + err nếu không nhận dạng được.
 */
std::string ensureAuto(const std::string& romDir, const std::string& set, std::string& err);
/**
 * Zip trùng tên driver nhưng vài file đã sửa (CRC khác): RomData trỏ thẳng tới các file trong zip. "" = không cần / không so được.
 */
std::string ensureKnownHack(const std::string& romDir, const std::string& set);

struct Candidate { std::string drv, full, dat; int missing = 0, crc = 0, changed = 0, fromParent = 0; };
/** Các driver giống zip nhất (để người dùng chọn thử). */
std::vector<Candidate> candidates(const std::string& romDir, const std::string& set, int limit);
/** Zip khớp TRỌN driver drv (mọi file đúng CRC, không thừa / thiếu) => nên chạy dưới đúng tên driver (//@alias). */
bool exactDriver(const std::string& romDir, const std::string& set, const std::string& drv);

/**
 * ROM đóng gói kiểu cũ / bản hack chia nhỏ chương trình (giống RomRepack.kt): tách / ghép thành zip chuẩn FBNeo,
 * lưu ở cacheDir (chỉ làm 1 lần). false = zip bình thường.
 * dat rỗng: chạy dưới tên driver drv bằng zip; dat khác rỗng ("//@merge…"): chạy bằng RomData + zip.
 */
struct Repacked { std::string drv, zip, dat; };
bool repack(const std::string& romDir, const std::string& set, const std::string& cacheDir, Repacked& out);

/** Ghim driver người dùng chọn (romdata_auto/<set>.dat, khoá lại). */
void pin(const std::string& romDir, const std::string& set, const std::string& dat);
/** Bỏ ghim (về tự động). */
void unpin(const std::string& romDir, const std::string& set);
/** Driver đang ghim ("" = tự động). */
std::string pinnedDriver(const std::string& romDir, const std::string& set);
}  // namespace RomMatch

}  // namespace fba
