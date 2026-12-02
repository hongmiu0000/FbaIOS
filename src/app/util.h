// Tiện ích chung: gói tin (giống NetClient.Writer/Reader bên Android), socket, zip, dấu vân tay ROM, cấu hình.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace fba {

// ---------- gói tin: [u32 độ dài (gồm 1 byte kiểu)] [u8 kiểu] [dữ liệu], little-endian ----------
struct Writer {
    std::vector<uint8_t> b;
    Writer& u8(int v) { b.push_back((uint8_t)v); return *this; }
    Writer& u16(int v) { u8(v & 0xff); u8((v >> 8) & 0xff); return *this; }
    Writer& u32(uint32_t v) { u8(v & 0xff); u8((v >> 8) & 0xff); u8((v >> 16) & 0xff); u8((v >> 24) & 0xff); return *this; }
    Writer& str(const std::string& s) { u16((int)s.size()); b.insert(b.end(), s.begin(), s.end()); return *this; }
    Writer& blob(const std::string& s) { u32((uint32_t)s.size()); b.insert(b.end(), s.begin(), s.end()); return *this; }
};

struct Reader {
    const uint8_t* b; size_t n; size_t p;
    Reader(const std::vector<uint8_t>& v, size_t start = 1) : b(v.data()), n(v.size()), p(start) {}
    int u8() { return p < n ? b[p++] : 0; }
    int u16() { int a = u8(); return a | (u8() << 8); }
    uint32_t u32() { uint32_t a = (uint32_t)u16(); return a | ((uint32_t)u16() << 16); }
    std::string str() { size_t l = (size_t)u16(); if (l > n - p) l = n - p; std::string s((const char*)b + p, l); p += l; return s; }
    std::string blob() { size_t l = u32(); if (l > n - p) l = n - p; std::string s((const char*)b + p, l); p += l; return s; }
    bool more(size_t k = 1) const { return p + k <= n; }
};

// ---------- socket ----------
void netInit();
/** Kết nối TCP "host:port" (mặc định cổng 7777). Trả về fd hoặc -1 (err = lý do). */
int tcpConnect(const std::string& addr, std::string& err, int timeoutMs = 8000);
bool sendFrame(int fd, int type, const std::vector<uint8_t>& payload);
/** Đọc đúng 1 gói (không đọc lố). out[0] = kiểu. false = mất kết nối. */
bool readFrame(int fd, std::vector<uint8_t>& out, uint32_t maxLen = 8u << 20);
void closeSocket(int fd);
void shutdownSocket(int fd);

// ---------- file / chuỗi ----------
/** Nạp dữ liệu nhúng trong exe; từ đó mọi đường dẫn trong dataDir chỉ đọc từ bản nhúng. false = exe bị sửa / hỏng. */
bool dataInit(const std::string& dataDir);
std::string readFile(const std::string& path);
std::string readHead(const std::string& path, size_t n);
bool writeFile(const std::string& path, const std::string& data);
bool fileExists(const std::string& path);
long long fileMtime(const std::string& path);   // giây Unix, 0 = không có
long long fileSize(const std::string& path);    // -1 = không có
bool isDir(const std::string& path);
bool makeDirs(const std::string& path);
std::vector<std::string> listDir(const std::string& path);   // tên file (không đường dẫn)
void removeTree(const std::string& path);
/** Đổi tên / chuyển file (ghi đè đích). Windows: đổi tên được cả exe / dll đang chạy. */
bool renamePath(const std::string& from, const std::string& to);
/** Liên kết cứng (cùng ổ đĩa) hoặc chép nếu không được. */
bool linkOrCopy(const std::string& src, const std::string& dst);
/** Đặt thuộc tính ẩn (Windows). */
void hidePath(const std::string& p);
std::string joinPath(const std::string& a, const std::string& b);
std::string baseName(const std::string& p);
std::string stemOf(const std::string& p);
std::string lower(std::string s);
std::string trim(const std::string& s);
bool startsWith(const std::string& s, const std::string& p);
bool endsWithI(const std::string& s, const std::string& suf);
std::vector<std::string> split(const std::string& s, char c);
std::string exeDir();
#ifdef FBA_IOS
/** iOS: thư mục Documents của app (ghi được, hiện trong ứng dụng Tệp). */
std::string docsDir();
#endif
std::string base64Decode(const std::string& s);
/** Giải nén zlib (deflate có header) — dùng cho dòng //@cheats: của phòng. */
bool zlibInflate(const std::string& in, std::string& out);

// ---------- zip ----------
struct ZipEntry { std::string name; uint32_t crc = 0; uint64_t size = 0; bool dir = false; };
bool zipList(const std::string& path, std::vector<ZipEntry>& out);
/** Đọc 1 file (theo tên, không phân biệt hoa thường, bỏ thư mục) trong zip. */
bool zipReadEntry(const std::string& zipPath, const std::string& name, std::string& out, size_t maxSize = 64u << 20);
/** Đọc mọi file trong zip (tên bỏ thư mục). */
bool zipReadAll(const std::string& zipPath, std::vector<std::pair<std::string, std::string>>& out, bool keepPaths = false);
/** Ghi zip không nén (tên trong zip, nội dung). */
bool zipWriteStored(const std::string& zipPath, const std::vector<std::pair<std::string, std::string>>& files);

uint32_t crc32Update(uint32_t crc, const void* data, size_t n);

/** Dấu vân tay ROM giống hệt NetFingerprint.of bên Android (để vào được cùng phòng). */
std::string romFingerprint(const std::string& zipPath, const std::string* romDataText);

// ---------- cấu hình (fbapc.ini cạnh file chạy) ----------
struct Config {
    std::map<std::string, std::string> kv;
    std::string path;
    void load(const std::string& p);
    void save() const;
    std::string get(const std::string& k, const std::string& def = "") const { auto it = kv.find(k); return it == kv.end() ? def : it->second; }
    void set(const std::string& k, const std::string& v) { kv[k] = v; }
};

}  // namespace fba
