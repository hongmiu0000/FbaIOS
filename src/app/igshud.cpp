#include "igshud.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

namespace fba {
namespace IgsHud {
namespace {

static const std::set<std::string> YTZY_SETS = {"kovfbaob5", "kovfbaob6", "kovfbaob6_vi", "kovfbaob9"};
static const std::set<std::string> SHP_289_SETS = {"kovfbao26", "kovshpdde"};
static const std::set<std::string> SHP_SETS = {"kovfbaob2", "kovfbaob3", "kovfbaob8", "kovytzy3", "kovytzyxcs32", "kovytzyxcs34", "kovzscs", "kovytzywscw", "kovqxzbws", "kovshpd3dw"};
static const std::set<std::string> PLUS_SETS = {"kovfbaob4", "kovpluststd78", "kovplusdora", "kov", "kovbl", "kov8"};

static const std::map<int, std::string> ITEMS_YTZY = {
    {0x01, u8"TỤ TIỄN"},
    {0x02, u8"CHU TƯỚC MŨ GIÁP"},
    {0x03, u8"ĐỘC KHÍ DŨNG"},
    {0x04, u8"ĐĨA NÉM"},
    {0x05, u8"BOM"},
    {0x06, u8"HUYỀN VŨ CHIẾN GIÁP"},
    {0x07, u8"KIM CHÂU"},
    {0x08, u8"BÒ CẠP ĐỘC TỬ"},
    {0x09, u8"ĐỘC PHIÊU"},
    {0x0A, u8"THIẾT LIÊN HOA"},
    {0x0B, u8"TRƯƠNG LĂNG KIẾM"},
    {0x0C, u8"TRƯƠNG GIÁC CÂN"},
    {0x0D, u8"THÁI THANH ĐAN TRẢI QUA"},
    {0x0E, u8"HOÀNG THẠCH CÔNG"},
    {0x0F, u8"CỬU TIẾT TRƯỢNG"},
    {0x10, u8"ẨN THÂN Y"},
    {0x11, u8"THẦN TIÊN BÚT"},
    {0x12, u8"CHIẾN THẦN ĐAI LƯNG"},
    {0x13, u8"THIÊN SƯ PHÙ"},
    {0x14, u8"XÍCH THỎ GIÀY LÍNH"},
    {0x15, u8"SA LẬU"},
    {0x16, u8"VIỆN QUÂN LỆNH"},
    {0x17, u8"CHIÊU AN TRẠNG"},
    {0x18, u8"THÁI A KIẾM"},
    {0x19, u8"Ỷ THIÊN KIẾM"},
    {0x1A, u8"THANH CÔNG KIẾM"},
    {0x1B, u8"NGƯỜI CÓ KHẢ NĂNG KIẾM"},
    {0x1C, u8"BẢO KIẾM KIẾM"},
    {0x1D, u8"THẤT TINH KIẾM"},
    {0x1E, u8"KIM HẠT VƯƠNG"},
    {0x1F, u8"BÙ NHÌN BÚP BÊ"},
    {0x20, u8"CHÚC DUNG LỆNH"},
    {0x21, u8"LÔI THẦN CHUY"},
    {0x22, u8"SỬ KÝ TÀN TRANG"},
    {0x23, u8"MIỄN TỬ KIM BÀI"},
    {0x24, u8"CHIẾU TƯỚNG ẤN"},
    {0x25, u8"THẤT TINH ĐÈN"},
    {0x26, u8"THANH TÚI THƯ"},
    {0x27, u8"KIM QUỸ YẾU LƯỢC"},
    {0x28, u8"HOÀ THỊ BÍCH"},
    {0x29, u8"VÔ DANH HỎA"},
    {0x2A, u8"BẠCH RƯỢU NGUYÊN CHẤT"},
    {0x2B, u8"KỲ LÂN CUNG"},
    {0x2C, u8"THÁI BÌNH YẾU THUẬT"},
    {0x2D, u8"THÁI BÌNH THANH LĨNH"},
    {0x2E, u8"THIÊN THUẪN THƯ"},
    {0x2F, u8"ĐỊA CHUI THƯ"},
    {0x30, u8"NHÂN LÁ CHẮN THƯ"},
    {0x31, u8"ĐỖ KHANG RƯỢU"},
    {0x32, u8"HOA 2"},
    {0x33, u8"HOA 3"},
    {0x34, u8"MÃ SIÊU KIẾM"},
    {0x35, u8"KHỔNG MINH KIẾM"},
    {0x36, u8"LỮ MÔNG"},
    {0x37, u8"TÀO PHI"},
    {0x38, u8"TÀO CHƯƠNG"},
    {0x39, u8"NGỤY DIÊN"},
    {0x3A, u8"TƯ MÃ Ý"},
    {0x3B, u8"HẠ HẦU ĐÔN"},
    {0x3C, u8"TẢ TỪ"},
    {0x3D, u8"HOÀNG CÁI"},
    {0x3E, u8"LỮ BỐ"},
    {0x3F, u8"HẠ HẦU UYÊN"},
    {0x40, u8"MẠNH LẤY ĐƯỢC"},
    {0x41, u8"MẠNH ƯU"},
    {0x42, u8"SA MA KHA"},
    {0x43, u8"A ĐẤU"},
    {0x44, u8"TÔN THƯỢNG HƯƠNG"},
    {0x45, u8"TÀO THÁO"},
    {0x46, u8"TRIỆT LÝ CÁT"},
    {0x47, u8"VIỆT CÁT"},
    {0x48, u8"QUAN VŨ"},
    {0x49, u8"TRƯƠNG PHI"},
    {0x4A, u8"TRIỆU VÂN"},
    {0x4B, u8"HOÀNG TRUNG"},
    {0x4C, u8"MÃ SIÊU"},
    {0x4D, u8"GIA CÁT LƯỢNG"},
    {0x4E, u8"TRƯƠNG LIÊU"},
    {0x4F, u8"ĐIÊU THIỀN"},
    {0x50, u8"LỤC TỐN"},
    {0x51, u8"THIẾT GIÁP BINH"},
    {0x52, u8"HỨA CHỬ"},
    {0x53, u8"TUẦN THÚ SƯ"},
    {0x57, u8"THƯƠNG BINH"},
    {0x58, u8"VIỆC BINH ĐAO"},
    {0x59, u8"CUNG TIẾN THỦ"},
    {0x5C, u8"HỎA TRÂU"},
    {0x5D, u8"BẠO HÙNG"},
    {0x5E, u8"ĐIỆN HỔ"},
    {0x5F, u8"BĂNG BÁO"},
    {0x81, u8"20000 ĐIỂM"},
    {0x82, u8"30000 ĐIỂM"},
    {0x83, u8"30000 ĐIỂM"},
    {0x84, u8"20000 ĐIỂM"},
    {0x85, u8"30000 ĐIỂM"},
    {0x86, u8"620000 ĐIỂM"},
    {0x87, u8"ĐẠI CƠM NẮM"},
    {0x88, u8"TIỂU CƠM NẮM"},
    {0x89, u8"ĐẠI BÁNH MÌ"},
    {0x8A, u8"TIỂU BÁNH MÌ"},
    {0x8B, u8"ĐẠI RƯỢU"},
    {0x8C, u8"ÍT RƯỢU"},
    {0x8D, u8"ĐÙI GÀ"},
    {0x8E, u8"NHÂN SÂM"},
    {0x8F, u8"MÀU NÂU NON"},
    {0x90, u8"HOÀNG ĐẠO"},
    {0x91, u8"TỬ ĐẠO"},
    {0x92, u8"ĐỘC HOA"},
    {0x93, u8"HOA CÚC"},
    {0x94, u8"HOA NHỎ"},
};

static const std::map<int, std::string> ITEMS_SHP = {
    {0x01, u8"TIẾN"},
    {0x02, u8"Y PHỤC"},
    {0x03, u8"ĐỘC KHÍ DŨNG"},
    {0x04, u8"ĐĨA NÉM"},
    {0x05, u8"BOM"},
    {0x06, u8"GIẦY"},
    {0x07, u8"KIM CHÂU"},
    {0x08, u8"BÒ CẠP ĐỘC TỬ"},
    {0x09, u8"ĐỘC PHIÊU"},
    {0x0A, u8"LIÊN HOA PHIÊU"},
    {0x0B, u8"TRƯƠNG LĂNG KIẾM"},
    {0x0C, u8"TRƯƠNG GIÁC CÂN"},
    {0x0D, u8"THÁI THANH ĐAN TRẢI QUA"},
    {0x0E, u8"HOÀNG THẠCH CÔNG"},
    {0x0F, u8"CỬU TIẾT TRƯỢNG"},
    {0x10, u8"ẨN THÂN Y"},
    {0x11, u8"THẦN TIÊN BÚT"},
    {0x12, u8"DÂN BINH SÁCH"},
    {0x13, u8"THIÊN SƯ PHÙ"},
    {0x14, u8"MŨ"},
    {0x15, u8"SA LẬU"},
    {0x16, u8"VIỆN QUÂN LỆNH"},
    {0x17, u8"CHIÊU AN TRẠNG"},
    {0x18, u8"THÁI VÀ KIẾM"},
    {0x19, u8"Ỷ THIÊN KIẾM"},
    {0x1A, u8"THANH THÉP KIẾM"},
    {0x1B, u8"NGƯỜI CÓ KHẢ NĂNG KIẾM"},
    {0x1C, u8"BẢO KIẾM KIẾM"},
    {0x1D, u8"THẤT TINH KIẾM"},
    {0x1E, u8"NHẪN"},
    {0x1F, u8"BÙ NHÌN BÚP BÊ"},
    {0x20, u8"CHÚC DUNG LỆNH"},
    {0x21, u8"LÔI THẦN CHUY"},
    {0x22, u8"SỬ KÝ TÀN TRANG"},
    {0x23, u8"MIỄN TỬ KIM BÀI"},
    {0x24, u8"BẠCH HỔ THẦN KHÍ"},
    {0x25, u8"THẤT TINH ĐÈN"},
    {0x26, u8"THANH TÚI THƯ"},
    {0x27, u8"KIM QUỸ YẾU LƯỢC"},
    {0x28, u8"HỒ LÔ"},
    {0x29, u8"VÔ DANH HỎA"},
    {0x2A, u8"ĐAI LƯNG"},
    {0x2B, u8"KỲ LÂN CUNG"},
    {0x2C, u8"THÁI BÌNH YẾU THUẬT"},
    {0x2D, u8"THÁI BÌNH THANH LĨNH"},
    {0x2E, u8"THIÊN CHUI THƯ"},
    {0x2F, u8"ĐỊA CHUI THƯ"},
    {0x30, u8"NHÂN CHUI THƯ"},
    {0x31, u8"ĐỖ KHANG RƯỢU"},
    {0x32, u8"BẠCH RƯỢU NGUYÊN CHẤT"},
    {0x33, u8"HOA 3"},
    {0x34, u8"KIM KIẾM"},
    {0x35, u8"KHỔNG MINH KIẾM"},
    {0x36, u8"LỮ MÔNG"},
    {0x37, u8"TÀO PHI"},
    {0x38, u8"TÀO CHƯƠNG"},
    {0x39, u8"NGỤY DIÊN"},
    {0x3A, u8"TƯ MÃ Ý"},
    {0x3B, u8"HẠ HẦU ĐÔN"},
    {0x3C, u8"TẢ TỪ"},
    {0x3D, u8"HOÀNG CÁI"},
    {0x3E, u8"LỮ BỐ"},
    {0x3F, u8"HẠ HẦU UYÊN"},
    {0x40, u8"MẠNH LẤY ĐƯỢC"},
    {0x41, u8"MẠNH ƯU"},
    {0x42, u8"SA MA KHA"},
    {0x43, u8"A ĐẤU"},
    {0x44, u8"TÔN THƯỢNG HƯƠNG"},
    {0x45, u8"TÀO THÁO"},
    {0x46, u8"TRIỆT LÝ CÁT"},
    {0x47, u8"VIỆT CÁT"},
    {0x48, u8"QUAN VŨ"},
    {0x49, u8"TRƯƠNG PHI"},
    {0x4A, u8"NAM RẤT CÂY ĐUỐC NỮ"},
    {0x4B, u8"TRIỆU VÂN"},
    {0x4C, u8"HOÀNG TRUNG"},
    {0x4D, u8"THIẾT GIÁP KỴ BINH"},
    {0x4E, u8"GIA CÁT LƯỢNG"},
    {0x4F, u8"ĐIÊU THIỀN"},
    {0x50, u8"NINJA"},
    {0x51, u8"THIẾT GIÁP BINH"},
    {0x52, u8"LỤC TỐN"},
    {0x53, u8"TUẦN THÚ SƯ"},
    {0x54, u8"HỨA CHỬ"},
    {0x55, u8"LƯU BỊ"},
    {0x56, u8"TRƯƠNG LIÊU"},
    {0x57, u8"THƯƠNG BINH"},
    {0x58, u8"VIỆC BINH ĐAO"},
    {0x59, u8"CUNG TIẾN THỦ"},
    {0x5A, u8"MÃ SIÊU"},
    {0x5B, u8"TÔN QUYỀN"},
    {0x5C, u8"HỎA TRÂU"},
    {0x5D, u8"BẠO HÙNG"},
    {0x5E, u8"ĐIỆN HỔ"},
    {0x5F, u8"BĂNG BÁO"},
    {0x60, u8"HỒN MÃ SIÊU"},
    {0x61, u8"TỪ HOẢNG"},
    {0x62, u8"HỒN TRIỆU VÂN"},
    {0x63, u8"CAM NINH"},
    {0x64, u8"TỬ Y"},
    {0x65, u8"TRÂU KIM"},
    {0x66, u8"TÀO THÁO"},
    {0x70, u8"MŨ (BỘ BẠO ĐÁNH)"},
    {0x71, u8"Y PHỤC"},
    {0x72, u8"ĐAI LƯNG"},
    {0x73, u8"GIẦY"},
    {0x74, u8"MŨ (BỘ SINH TỒN)"},
    {0x75, u8"Y PHỤC"},
    {0x76, u8"ĐAI LƯNG"},
    {0x77, u8"GIẦY"},
    {0x78, u8"MŨ (BỘ HÚT MÁU)"},
    {0x79, u8"Y PHỤC"},
    {0x7A, u8"ĐAI LƯNG"},
    {0x7B, u8"GIẦY"},
    {0x7C, u8"THANH LONG THẦN KHÍ"},
    {0x7D, u8"CHU TƯỚC THẦN KHÍ"},
    {0x7E, u8"HUYỀN VŨ THẦN KHÍ"},
    {0x7F, u8"XE GỖ"},
    {0x81, u8"20000 ĐIỂM"},
    {0x82, u8"30000 ĐIỂM"},
    {0x83, u8"30000 ĐIỂM"},
    {0x84, u8"20000 ĐIỂM"},
    {0x85, u8"30000 ĐIỂM"},
    {0x86, u8"620000 ĐIỂM"},
    {0x87, u8"ĐẠI CƠM NẮM"},
    {0x88, u8"TIỂU CƠM NẮM"},
    {0x89, u8"ĐẠI BÁNH MÌ"},
    {0x8A, u8"TIỂU BÁNH MÌ"},
    {0x8B, u8"ĐẠI RƯỢU"},
    {0x8C, u8"ÍT RƯỢU"},
    {0x8D, u8"ĐÙI GÀ"},
    {0x8E, u8"NHÂN SÂM"},
    {0x8F, u8"MÀU NÂU NON"},
    {0x90, u8"HOÀNG ĐẠO"},
    {0x91, u8"TỬ ĐẠO"},
    {0x92, u8"ĐỘC HOA"},
    {0x93, u8"HOA CÚC"},
    {0x94, u8"HOA NHỎ"},
};

static const std::map<int, std::string> ITEMS_PLUS = {
    {0x01, u8"TỤ TIỄN"},
    {0x02, u8"BẠCH SẮC ĐẠN CHÂU"},
    {0x03, u8"ĐỘC KHÍ ĐỒNG"},
    {0x04, u8"ĐĨA NÉM"},
    {0x05, u8"BOM"},
    {0x06, u8"ĐẠN CHÂU"},
    {0x07, u8"THIẾT CHÂU"},
    {0x08, u8"BÒ CẠP ĐỘC"},
    {0x09, u8"ĐỘC NGỌN"},
    {0x0A, u8"THIẾT LIÊN HOA"},
    {0x0B, u8"TRƯƠNG LĂNG KIẾM"},
    {0x0C, u8"TRƯƠNG GIÁC CÂN"},
    {0x0D, u8"THÁI THANH ĐAN TRẢI QUA"},
    {0x0E, u8"HOÀNG CÔNG THẠCH"},
    {0x0F, u8"CỬU TIẾT Ỷ VÀO"},
    {0x10, u8"ẨN THÂN Y"},
    {0x11, u8"THẦN TIÊN BÚT"},
    {0x12, u8"NGỰ PHONG THUẬT"},
    {0x13, u8"THIÊN SƯ PHÙ"},
    {0x14, u8"MỄ ĐIỀN CỘNG"},
    {0x15, u8"SA LẬU"},
    {0x16, u8"VIỆN QUÂN LỆNH"},
    {0x17, u8"CHIÊU AN TRẠNG"},
    {0x18, u8"BẠO KIẾM"},
    {0x19, u8"HỎA KIẾM"},
    {0x1A, u8"BĂNG KIẾM"},
    {0x1B, u8"ĐIỆN KIẾM"},
    {0x1C, u8"BẦU TRỜI KHÔI"},
    {0x1D, u8"ĐỖ KHANG RƯỢU"},
    {0x1E, u8"KIM HẠT"},
    {0x1F, u8"BÙ NHÌN BÚP BÊ"},
    {0x20, u8"CHÚC DUNG LỆNH"},
    {0x21, u8"LÔI THẦN CHUY"},
    {0x22, u8"PHÁ CHÉM KIẾM 🗡️"},
    {0x23, u8"MIỄN TỬ KIM BÀI"},
    {0x24, u8"PHỤC LONG LÁ CHẮN 🛡️"},
    {0x25, u8"THẤT TINH ĐÈN"},
    {0x26, u8"THANH TÚI THƯ"},
    {0x27, u8"KIM QUỸ YẾU LƯỢC"},
    {0x28, u8"HOÀ THỊ BÍCH"},
    {0x29, u8"VÔ DANH HỎA"},
    {0x2A, u8"PHƯƠNG THIÊN HỌA KÍCH"},
    {0x2B, u8"TÔN TỬ BINH PHÁP"},
    {0x2C, u8"THÁI BÌNH YẾU THUẬT"},
    {0x2D, u8"THÁI BÌNH THANH LĨNH"},
    {0x2E, u8"THIÊN CHUI THƯ"},
    {0x2F, u8"ĐỊA CHUI THƯ"},
    {0x30, u8"NHÂN CHUI THƯ"},
    {0x86, u8"20000 ĐIỂM"},
    {0x87, u8"ĐẠI CƠM NẮM"},
    {0x88, u8"TIỂU CƠM NẮM"},
    {0x89, u8"ĐẠI BÁNH MÌ"},
    {0x8A, u8"TIỂU BÁNH MÌ"},
    {0x8B, u8"ĐẠI RƯỢU"},
    {0x8C, u8"ÍT RƯỢU"},
    {0x8D, u8"ĐÙI GÀ"},
    {0x8E, u8"NHÂN SÂM"},
    {0x8F, u8"MÀU NÂU NON"},
    {0x90, u8"HOÀNG ĐẠO"},
    {0x91, u8"TỬ ĐẠO"},
    {0x92, u8"ĐỘC HOA"},
    {0x93, u8"HOA CÚC"},
    {0x94, u8"HOA NHỎ"},
};

static const std::map<int, std::string> ITEMS_OLDS = {
    {0x02, u8"ĐAO (KIM)"},
    {0x03, u8"CÂY ĐUỐC (HỎA)"},
    {0x04, u8"TỊCH LỊCH ĐẠN (HỎA)"},
    {0x05, u8"HỎA PHIẾN (HỎA)"},
    {0x06, u8"BĂNG PHIẾN (THỦY)"},
    {0x07, u8"KÍNH CHIẾU YÊU (HỎA)"},
    {0x08, u8"THIÊN SƯ PHÙ (THỔ)"},
    {0x09, u8"LẢ LƯỚT BẢO THÁP (THỔ)"},
    {0x0A, u8"XOAY VÒNG ĐAO (KIM)"},
    {0x0B, u8"CÀN KHÔN HỒ LÔ (THỔ)"},
    {0x0C, u8"VÔ ẢNH ĐAO (KIM)"},
    {0x0D, u8"ĐỘT MỘC TRANG (MỘC)"},
    {0x0E, u8"HÀN BĂNG CHƯỞNG (THỦY)"},
    {0x0F, u8"SAO BẮC ĐẨU HỎA (HỎA)"},
    {0x10, u8"ĐỊA SÁT CÔNG (THỔ)"},
    {0x11, u8"S(VÔ HIỆU ĐẠO CỤ)"},
    {0x12, u8"ĐỊNH PHONG CHÂU (MỘC)"},
    {0x13, u8"LÔI ĐIỆN KÍCH (MỘC)"},
    {0x14, u8"HUYỀN BĂNG PHỦ (THỦY)"},
    {0x15, u8"HỎA VÂN ĐAO (HỎA)"},
    {0x16, u8"THÍCH ÁCH KIẾM (KIM)"},
    {0x17, u8"KIM CƯƠNG CHÚ (THỔ)"},
    {0x18, u8"GIỌT MÁU"},
    {0x19, u8"ẨN CHUI CHÂU"},
    {0x1A, u8"VĨNH HẰNG BẢO CHÂU"},
    {0x1B, u8"DIỆT CẢNH THẠCH"},
    {0x1C, u8"BÁT QUÁI THƯỢC"},
    {0x1D, u8"CÀN KHÔN BẢO KIẾM (KIM)"},
    {0x1E, u8"LONG CHÂU"},
    {0x1F, u8"KỲ MÔN HỘ GIÁP (VÔ HIỆU ĐẠO CỤ)"},
};

std::string lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }
bool starts(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }
const std::string* find(const std::map<int, std::string>& m, int id) { auto it = m.find(id); return it == m.end() ? nullptr : &it->second; }

}  // namespace

int profileFor(const std::string& setIn, const std::string& parentIn) {
    const std::string s = lower(setIn), p = lower(parentIn);
    if (YTZY_SETS.count(s) || (starts(s, "kovytzy") && !SHP_SETS.count(s) && !SHP_289_SETS.count(s))) return PROF_KOV_YTZY;
    if (SHP_289_SETS.count(s) || starts(s, "kovshpdde") || p == "kovshpdde") return PROF_KOV_SHP_289;
    if (SHP_SETS.count(s) || starts(s, "kovshp") || p == "kovshp" || starts(s, "kovassg") || starts(s, "kovgsyx") || starts(s, "kovlsyx")) return PROF_KOV_SHP;
    if (s == "kovfbaob7" || ((starts(s, "kov2") || p == "kov2" || p == "kov2p") && !starts(s, "kov2nl") && p != "kov2nl")) return PROF_KOV2;
    if (starts(s, "kovsh") || p == "kovsh" || starts(s, "kovqhsgs") || s == "kovfyzq4in1") return PROF_KOV_SH;
    if (PLUS_SETS.count(s) || starts(s, "kovplus") || p == "kovplus" || p == "kov" ||
        starts(s, "kov1") || starts(s, "kovsgqyz") || starts(s, "kovphsqj") || starts(s, "kovpxb") ||
        starts(s, "kovptstd") || starts(s, "kovhsqj") || starts(s, "kovfczl") || starts(s, "kovlsqh") ||
        starts(s, "kovlswz") || starts(s, "kovp12") || starts(s, "kovdf") || starts(s, "kovem")) return PROF_KOV_PLUS;
    if (starts(s, "orlegend") || p == "orlegend") return PROF_ORLEGEND;
    if (starts(s, "oldsplus") || p == "oldsplus") return PROF_OLDSPLUS;
    if (starts(s, "olds103")) return PROF_OLDS103;
    if (s == "olds" || starts(s, "olds100") || starts(s, "oldsdsgl") || starts(s, "oldsmx") || p == "olds") return PROF_OLDS100;
    return PROF_NONE;
}

bool supportsItems(int profile) {
    return profile == PROF_KOV_YTZY || profile == PROF_KOV_SHP || profile == PROF_KOV_SHP_289 || profile == PROF_KOV_PLUS;
}

std::vector<std::string> itemFolders(int profile, const std::string& gameSet) {
    const std::string s = lower(gameSet);
    switch (profile) {
        case PROF_KOV_YTZY:
            if (s == "kovfbaob6" || s == "kovfbaob6_vi" || starts(s, "kovytzyws5")) return {"833", "98666", "525"};
            return {"98666", "833", "525"};
        case PROF_KOV_SHP:
        case PROF_KOV_SHP_289: return {"525", "833", "136"};
        case PROF_KOV_PLUS: return {"136", "525", "833"};
        default: return {};
    }
}

std::string itemName(int profile, int id) {
    if (id <= 0) return "";
    const std::string* f = nullptr;
    switch (profile) {
        case PROF_KOV_YTZY: f = find(ITEMS_YTZY, id); if (!f) f = find(ITEMS_SHP, id); break;
        case PROF_KOV_SHP:
        case PROF_KOV_SHP_289: f = find(ITEMS_SHP, id); if (!f) f = find(ITEMS_YTZY, id); break;
        case PROF_KOV_PLUS: f = find(ITEMS_PLUS, id); if (!f) f = find(ITEMS_SHP, id); break;
        case PROF_ORLEGEND: case PROF_OLDS100: case PROF_OLDS103: case PROF_OLDSPLUS: f = find(ITEMS_OLDS, id); break;
        default: f = find(ITEMS_SHP, id); break;
    }
    if (f) return *f;
    char buf[32];
    snprintf(buf, sizeof buf, "VẬT PHẨM #%02X", id);
    return buf;
}

}  // namespace IgsHud
}  // namespace fba
