#include "util.h"
#include "../core/plat.h"
#include "miniz.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace fba {

// ======================= socket =======================
void netInit() {
#ifdef _WIN32
    static bool done = false;
    if (!done) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); done = true; }
#endif
}

int tcpConnect(const std::string& addrIn, std::string& err, int timeoutMs) {
    netInit();
    std::string a = trim(addrIn);
    if (startsWith(a, "tcp://")) a = a.substr(6);
    std::string host = a, port = "7777";
    size_t c = a.rfind(':');
    if (c != std::string::npos && c + 1 < a.size() && a.find_first_not_of("0123456789", c + 1) == std::string::npos) {
        host = a.substr(0, c); port = a.substr(c + 1);
    }
    addrinfo hints{}, *res = nullptr;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) { err = "Không tìm thấy máy chủ " + host; return -1; }
    int fd = -1;
    for (addrinfo* r = res; r; r = r->ai_next) {
        int s = (int)socket(r->ai_family, r->ai_socktype, r->ai_protocol);
        if (s < 0) continue;
        // kết nối có hạn thời gian
#ifdef _WIN32
        u_long nb = 1; ioctlsocket((SOCKET)s, FIONBIO, &nb);
        int rc = connect((SOCKET)s, r->ai_addr, (int)r->ai_addrlen);
        bool ok = rc == 0;
        if (!ok && WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set w; FD_ZERO(&w); FD_SET((SOCKET)s, &w);
            fd_set e; FD_ZERO(&e); FD_SET((SOCKET)s, &e);
            timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
            ok = select(0, nullptr, &w, &e, &tv) > 0 && FD_ISSET((SOCKET)s, &w);
        }
        nb = 0; ioctlsocket((SOCKET)s, FIONBIO, &nb);
#else
        int fl = fcntl(s, F_GETFL, 0); fcntl(s, F_SETFL, fl | O_NONBLOCK);
        int rc = connect(s, r->ai_addr, r->ai_addrlen);
        bool ok = rc == 0;
        if (!ok && errno == EINPROGRESS) {
            pollfd p{s, POLLOUT, 0};
            if (poll(&p, 1, timeoutMs) > 0) { int e = 0; socklen_t l = sizeof e; getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &l); ok = e == 0; }
        }
        fcntl(s, F_SETFL, fl);
#endif
        if (ok) { fd = s; break; }
        sock_close(s);
    }
    freeaddrinfo(res);
    if (fd < 0) { err = "Không kết nối được máy chủ " + addrIn; return -1; }
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof(one));
    return fd;
}

static bool sendAll(int fd, const uint8_t* d, size_t n) {
    while (n) {
        int w = (int)send(fd, (const char*)d, (int)n, MSG_NOSIGNAL);
        if (w <= 0) { if (w < 0 && errno == EINTR) continue; return false; }
        d += w; n -= (size_t)w;
    }
    return true;
}

static bool recvAll(int fd, uint8_t* d, size_t n) {
    while (n) {
        int r = (int)recv(fd, (char*)d, (int)n, 0);
        if (r <= 0) { if (r < 0 && errno == EINTR) continue; return false; }
        d += r; n -= (size_t)r;
    }
    return true;
}

bool sendFrame(int fd, int type, const std::vector<uint8_t>& p) {
    std::vector<uint8_t> b(5 + p.size());
    uint32_t len = (uint32_t)p.size() + 1;
    b[0] = len; b[1] = len >> 8; b[2] = len >> 16; b[3] = len >> 24; b[4] = (uint8_t)type;
    if (!p.empty()) memcpy(b.data() + 5, p.data(), p.size());
    return sendAll(fd, b.data(), b.size());
}

bool readFrame(int fd, std::vector<uint8_t>& out, uint32_t maxLen) {
    uint8_t h[4];
    if (!recvAll(fd, h, 4)) return false;
    uint32_t len = h[0] | (h[1] << 8) | (h[2] << 16) | ((uint32_t)h[3] << 24);
    if (len == 0 || len > maxLen) return false;
    out.resize(len);
    return recvAll(fd, out.data(), len);
}

void closeSocket(int fd) { if (fd >= 0) sock_close(fd); }
void shutdownSocket(int fd) { if (fd >= 0) shutdown(fd, SHUT_RDWR); }

// ======================= file / chuỗi =======================
#ifdef _WIN32
static FILE* openU(const std::string& p, const char* mode) {
    std::wstring m(mode, mode + strlen(mode));
    return _wfopen(plat_widen(p).c_str(), m.c_str());
}
#else
static FILE* openU(const std::string& p, const char* mode) { return fopen(p.c_str(), mode); }
#endif

// ======================= dữ liệu nhúng trong exe (data/ cũ) =======================
extern "C" const unsigned char fba_pak_start[];
extern "C" const unsigned char fba_pak_end[];
namespace {
mz_zip_archive g_pak;
std::string g_pakPlain, g_pakRoot;
bool g_pakOk = false;
std::string normPath(std::string p) {
    std::replace(p.begin(), p.end(), '\\', '/');
#ifdef _WIN32
    std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return (char)tolower(c); });
#endif
    return p;
}
/** path nằm trong thư mục data/ => tên tương đối trong gói. */
bool pakRel(const std::string& path, std::string& rel) {
    if (g_pakRoot.empty()) return false;
    std::string n = normPath(path);
    if (n.size() <= g_pakRoot.size() + 1 || n.compare(0, g_pakRoot.size(), g_pakRoot) != 0 || n[g_pakRoot.size()] != '/') return false;
    rel = n.substr(g_pakRoot.size() + 1);
    return true;
}
int pakFind(const std::string& rel) { return g_pakOk ? mz_zip_reader_locate_file(&g_pak, rel.c_str(), nullptr, 0) : -1; }
}  // namespace

bool dataInit(const std::string& dataDir) {
    g_pakRoot = normPath(dataDir);
    while (!g_pakRoot.empty() && g_pakRoot.back() == '/') g_pakRoot.pop_back();
    size_t n = (size_t)(fba_pak_end - fba_pak_start);
    if (n < 12 || memcmp(fba_pak_start, "FPK1", 4) != 0) return false;
    uint32_t len, crc;
    memcpy(&len, fba_pak_start + 4, 4); memcpy(&crc, fba_pak_start + 8, 4);
    if (len != n - 12) return false;
    g_pakPlain.assign((const char*)fba_pak_start + 12, len);
    uint64_t x = 0x9E3779B97F4A7C15ULL ^ (uint64_t)len;
    for (size_t i = 0; i < len; i += 8) {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        for (size_t j = 0; j < 8 && i + j < len; ++j) g_pakPlain[i + j] ^= (char)(x >> (8 * j));
    }
    if ((uint32_t)mz_crc32(MZ_CRC32_INIT, (const unsigned char*)g_pakPlain.data(), len) != crc) { g_pakPlain.clear(); return false; }
    memset(&g_pak, 0, sizeof g_pak);
    g_pakOk = mz_zip_reader_init_mem(&g_pak, g_pakPlain.data(), g_pakPlain.size(), 0);
    return g_pakOk;
}

static bool pakRead(const std::string& rel, std::string& out) {
    int i = pakFind(rel);
    if (i < 0) return false;
    size_t sz = 0;
    void* d = mz_zip_reader_extract_to_heap(&g_pak, (mz_uint)i, &sz, 0);
    if (!d) return false;
    out.assign((const char*)d, sz);
    mz_free(d);
    return true;
}

std::string readFile(const std::string& path) {
    std::string rel;
    if (pakRel(path, rel)) { std::string s; pakRead(rel, s); return s; }   // data/: chỉ lấy bản nhúng, bỏ qua file ngoài
    FILE* f = openU(path, "rb");
    if (!f) return "";
    std::string s;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}

std::string readHead(const std::string& path, size_t n) {
    FILE* f = openU(path, "rb");
    if (!f) return "";
    std::string s(n, '\0');
    s.resize(fread(&s[0], 1, n, f));
    fclose(f);
    return s;
}

bool writeFile(const std::string& path, const std::string& data) {
    FILE* f = openU(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    return ok;
}

#ifdef _WIN32
bool fileExists(const std::string& p) { { std::string r; if (pakRel(p, r)) return pakFind(r) >= 0; } DWORD a = GetFileAttributesW(plat_widen(p).c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
long long fileMtime(const std::string& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(plat_widen(p).c_str(), GetFileExInfoStandard, &d)) return 0;
    return (((long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime) / 10000000LL - 11644473600LL;
}
long long fileSize(const std::string& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(plat_widen(p).c_str(), GetFileExInfoStandard, &d)) return -1;
    return ((long long)d.nFileSizeHigh << 32) | d.nFileSizeLow;
}
bool isDir(const std::string& p) { DWORD a = GetFileAttributesW(plat_widen(p).c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
bool makeDirs(const std::string& p) {
    if (p.empty() || isDir(p)) return true;
    size_t s = p.find_last_of("/\\");
    if (s != std::string::npos && s > 0) makeDirs(p.substr(0, s));
    return CreateDirectoryW(plat_widen(p).c_str(), nullptr) || isDir(p);
}
static std::string narrow(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}
std::vector<std::string> listDir(const std::string& p) {
    std::vector<std::string> out;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW(plat_widen(joinPath(p, "*")).c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        std::string n = narrow(d.cFileName);
        if (n != "." && n != "..") out.push_back(n);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    return out;
}
void removeTree(const std::string& p) {
    if (isDir(p)) {
        for (auto& n : listDir(p)) removeTree(joinPath(p, n));
        RemoveDirectoryW(plat_widen(p).c_str());
    } else DeleteFileW(plat_widen(p).c_str());
}
void hidePath(const std::string& p) {
    DWORD a = GetFileAttributesW(plat_widen(p).c_str());
    if (a != INVALID_FILE_ATTRIBUTES) SetFileAttributesW(plat_widen(p).c_str(), a | FILE_ATTRIBUTE_HIDDEN);
}

bool linkOrCopy(const std::string& src, const std::string& dst) {
    if (CreateHardLinkW(plat_widen(dst).c_str(), plat_widen(src).c_str(), nullptr)) return true;
    return CopyFileW(plat_widen(src).c_str(), plat_widen(dst).c_str(), FALSE) != 0;
}
bool renamePath(const std::string& a, const std::string& b) {
    return MoveFileExW(plat_widen(a).c_str(), plat_widen(b).c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}
std::string exeDir() {
    wchar_t b[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, b, MAX_PATH * 2);
    std::string s = narrow(std::wstring(b, n).c_str());
    size_t k = s.find_last_of("\\/");
    return k == std::string::npos ? "." : s.substr(0, k);
}
#else
bool fileExists(const std::string& p) { { std::string r; if (pakRel(p, r)) return pakFind(r) >= 0; } struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode); }
long long fileMtime(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 ? (long long)st.st_mtime : 0; }
long long fileSize(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 ? (long long)st.st_size : -1; }
bool isDir(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode); }
bool makeDirs(const std::string& p) {
    if (p.empty() || isDir(p)) return true;
    size_t s = p.find_last_of('/');
    if (s != std::string::npos && s > 0) makeDirs(p.substr(0, s));
    return mkdir(p.c_str(), 0755) == 0 || isDir(p);
}
std::vector<std::string> listDir(const std::string& p) {
    std::vector<std::string> out;
    DIR* d = opendir(p.c_str());
    if (!d) return out;
    while (dirent* e = readdir(d)) { std::string n = e->d_name; if (n != "." && n != "..") out.push_back(n); }
    closedir(d);
    return out;
}
void removeTree(const std::string& p) {
    struct stat st;
    if (lstat(p.c_str(), &st) != 0) return;
    if (S_ISDIR(st.st_mode)) { for (auto& n : listDir(p)) removeTree(joinPath(p, n)); rmdir(p.c_str()); }
    else unlink(p.c_str());
}
void hidePath(const std::string&) {}   // tên bắt đầu bằng dấu chấm đã là ẩn
bool renamePath(const std::string& a, const std::string& b) { return rename(a.c_str(), b.c_str()) == 0; }
bool linkOrCopy(const std::string& src, const std::string& dst) {
    if (symlink(src.c_str(), dst.c_str()) == 0) return true;
    return writeFile(dst, readFile(src));
}
#if !defined(FBA_IOS)   // iOS: exeDir() = thư mục tài nguyên của app (src/ios/ios_plat.mm)
std::string exeDir() {
    char b[4096];
    ssize_t n = readlink("/proc/self/exe", b, sizeof b - 1);
    if (n <= 0) return ".";
    std::string s(b, (size_t)n);
    return s.substr(0, s.find_last_of('/'));
}
#endif
#endif

std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    char last = a.back();
    if (last == '/' || last == '\\') return a + b;
#ifdef _WIN32
    return a + "\\" + b;
#else
    return a + "/" + b;
#endif
}
std::string baseName(const std::string& p) { size_t k = p.find_last_of("/\\"); return k == std::string::npos ? p : p.substr(k + 1); }
std::string stemOf(const std::string& p) { std::string b = baseName(p); size_t d = b.rfind('.'); return d == std::string::npos ? b : b.substr(0, d); }
std::string lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a'); return s; }
std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
bool startsWith(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
bool endsWithI(const std::string& s, const std::string& suf) { return s.size() >= suf.size() && lower(s.substr(s.size() - suf.size())) == lower(suf); }
std::vector<std::string> split(const std::string& s, char c) {
    std::vector<std::string> out;
    size_t a = 0;
    while (true) { size_t b = s.find(c, a); out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 1; }
    return out;
}

std::string base64Decode(const std::string& s) {
    static int T[256];
    static bool init = false;
    if (!init) {
        for (int& t : T) t = -1;
        const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) T[(uint8_t)a[i]] = i;
        init = true;
    }
    std::string out;
    int val = 0, bits = -8;
    for (unsigned char c : s) {
        if (T[c] < 0) continue;
        val = (val << 6) + T[c]; bits += 6;
        if (bits >= 0) { out.push_back((char)((val >> bits) & 0xff)); bits -= 8; }
    }
    return out;
}

bool zlibInflate(const std::string& in, std::string& out) {
    size_t len = 0;
    void* p = tinfl_decompress_mem_to_heap(in.data(), in.size(), &len, TINFL_FLAG_PARSE_ZLIB_HEADER);
    if (!p) return false;
    out.assign((const char*)p, len);
    mz_free(p);
    return true;
}

// ======================= đọc / ghi file trong zip (miniz) =======================
bool zipReadEntry(const std::string& zipPath, const std::string& name, std::string& out, size_t maxSize) {
    FILE* f = openU(zipPath, "rb");
    if (!f) return false;
    mz_zip_archive z;
    memset(&z, 0, sizeof z);
    bool ok = false;
    if (mz_zip_reader_init_cfile(&z, f, 0, 0)) {
        int n = (int)mz_zip_reader_get_num_files(&z);
        for (int i = 0; i < n && !ok; ++i) {
            mz_zip_archive_file_stat st;
            if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory) continue;
            std::string fn = st.m_filename;
            size_t sl = fn.find_last_of("/\\");
            if (sl != std::string::npos) fn = fn.substr(sl + 1);
            if (lower(fn) != lower(name) || st.m_uncomp_size > maxSize) continue;
            size_t len = 0;
            void* p = mz_zip_reader_extract_to_heap(&z, i, &len, 0);
            if (p) { out.assign((const char*)p, len); mz_free(p); ok = true; }
        }
        mz_zip_reader_end(&z);
    }
    fclose(f);
    return ok;
}

bool zipReadAll(const std::string& zipPath, std::vector<std::pair<std::string, std::string>>& out, bool keepPaths) {
    FILE* f = openU(zipPath, "rb");
    if (!f) return false;
    mz_zip_archive z;
    memset(&z, 0, sizeof z);
    bool ok = false;
    if (mz_zip_reader_init_cfile(&z, f, 0, 0)) {
        ok = true;
        int n = (int)mz_zip_reader_get_num_files(&z);
        for (int i = 0; i < n && ok; ++i) {
            mz_zip_archive_file_stat st;
            if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory) continue;
            size_t len = 0;
            void* p = mz_zip_reader_extract_to_heap(&z, i, &len, 0);
            if (!p) { ok = false; break; }
            std::string fn = st.m_filename;
            size_t sl = fn.find_last_of("/\\");
            if (sl != std::string::npos && !keepPaths) fn = fn.substr(sl + 1);
            out.push_back({fn, std::string((const char*)p, len)});
            mz_free(p);
        }
        mz_zip_reader_end(&z);
    }
    fclose(f);
    return ok;
}

bool zipWriteStored(const std::string& zipPath, const std::vector<std::pair<std::string, std::string>>& files) {
    mz_zip_archive z;
    memset(&z, 0, sizeof z);
    if (!mz_zip_writer_init_heap(&z, 0, 0)) return false;
    bool ok = true;
    for (auto& f : files) ok = ok && mz_zip_writer_add_mem(&z, f.first.c_str(), f.second.data(), f.second.size(), MZ_NO_COMPRESSION);
    void* buf = nullptr;
    size_t len = 0;
    ok = ok && mz_zip_writer_finalize_heap_archive(&z, &buf, &len);
    if (ok) ok = writeFile(zipPath, std::string((const char*)buf, len));
    mz_zip_writer_end(&z);
    return ok;
}

// ======================= zip (đọc thư mục trung tâm) =======================
static uint16_t rd16(const uint8_t* p) { return p[0] | (p[1] << 8); }
static uint32_t rd32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

bool zipList(const std::string& path, std::vector<ZipEntry>& out) {
    out.clear();
    FILE* f = openU(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    long tail = std::min<long>(size, 65557);
    std::vector<uint8_t> t((size_t)tail);
    fseek(f, size - tail, SEEK_SET);
    if (fread(t.data(), 1, t.size(), f) != t.size()) { fclose(f); return false; }
    long eocd = -1;
    for (long i = tail - 22; i >= 0; --i) if (rd32(&t[(size_t)i]) == 0x06054b50) { eocd = i; break; }
    if (eocd < 0) { fclose(f); return false; }
    uint64_t cdSize = rd32(&t[eocd + 12]), cdOff = rd32(&t[eocd + 16]);
    uint32_t count = rd16(&t[eocd + 10]);
    // zip64
    if (cdOff == 0xffffffffu || count == 0xffff) {
        long loc = eocd - 20;
        if (loc >= 0 && rd32(&t[loc]) == 0x07064b50) {
            uint8_t z[56];
            uint64_t z64 = rd32(&t[loc + 8]) | ((uint64_t)rd32(&t[loc + 12]) << 32);
            fseek(f, (long)z64, SEEK_SET);
            if (fread(z, 1, 56, f) == 56 && rd32(z) == 0x06064b50) {
                count = (uint32_t)(rd32(z + 32));
                cdSize = rd32(z + 40) | ((uint64_t)rd32(z + 44) << 32);
                cdOff = rd32(z + 48) | ((uint64_t)rd32(z + 52) << 32);
            }
        }
    }
    std::vector<uint8_t> cd((size_t)cdSize);
    fseek(f, (long)cdOff, SEEK_SET);
    bool ok = fread(cd.data(), 1, cd.size(), f) == cd.size();
    fclose(f);
    if (!ok) return false;
    size_t p = 0;
    for (uint32_t i = 0; i < count && p + 46 <= cd.size(); ++i) {
        if (rd32(&cd[p]) != 0x02014b50) break;
        ZipEntry e;
        e.crc = rd32(&cd[p + 16]);
        uint64_t usize = rd32(&cd[p + 24]);
        uint16_t nl = rd16(&cd[p + 28]), el = rd16(&cd[p + 30]), cl = rd16(&cd[p + 32]);
        e.name.assign((const char*)&cd[p + 46], nl);
        if (usize == 0xffffffffu) {   // zip64 extra
            size_t x = p + 46 + nl, xe = x + el;
            while (x + 4 <= xe && x + 4 <= cd.size()) {
                uint16_t id = rd16(&cd[x]), sz = rd16(&cd[x + 2]);
                if (id == 1 && sz >= 8) { usize = rd32(&cd[x + 4]) | ((uint64_t)rd32(&cd[x + 8]) << 32); break; }
                x += 4 + sz;
            }
        }
        e.size = usize;
        e.dir = !e.name.empty() && (e.name.back() == '/' || e.name.back() == '\\');
        out.push_back(e);
        p += 46 + nl + el + cl;
    }
    return true;
}

uint32_t crc32Update(uint32_t crc, const void* data, size_t n) {
    static uint32_t T[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; T[i] = c; }
        init = true;
    }
    crc = ~crc;
    const uint8_t* p = (const uint8_t*)data;
    while (n--) crc = T[(crc ^ *p++) & 0xff] ^ (crc >> 8);
    return ~crc;
}

std::string romFingerprint(const std::string& zipPath, const std::string* dat) {
    uint32_t crc = 0;
    std::vector<ZipEntry> es;
    if (zipList(zipPath, es)) {
        std::vector<std::string> items;
        for (auto& e : es) {
            if (e.dir || endsWithI(e.name, ".txt")) continue;
            items.push_back(std::to_string(e.crc) + ":" + std::to_string(e.size));
        }
        std::sort(items.begin(), items.end());   // giống List<String>.sorted() (so từng ký tự)
        for (auto& s : items) crc = crc32Update(crc, s.data(), s.size());
    } else {
        FILE* f = openU(zipPath, "rb");
        long sz = 0;
        if (f) { fseek(f, 0, SEEK_END); sz = ftell(f); fclose(f); }
        std::string s = std::to_string(sz);
        crc = crc32Update(crc, s.data(), s.size());
    }
    if (dat) {
        for (std::string line : split(*dat, '\n')) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (startsWith(line, "//") || startsWith(lower(line), "zipname")) continue;
            std::string t = trim(line);
            crc = crc32Update(crc, t.data(), t.size());
        }
    }
    char b[16];
    snprintf(b, sizeof b, "%x", crc);
    return b;
}

// ======================= cấu hình =======================
void Config::load(const std::string& p) {
    path = p;
    kv.clear();
    for (auto& line : split(readFile(p), '\n')) {
        std::string l = trim(line);
        size_t e = l.find('=');
        if (l.empty() || l[0] == '#' || e == std::string::npos) continue;
        kv[trim(l.substr(0, e))] = trim(l.substr(e + 1));
    }
}

void Config::save() const {
    std::string s = "# Cấu hình FBA Online PC\n";
    for (auto& [k, v] : kv) s += k + "=" + v + "\n";
    writeFile(path, s);
}

}  // namespace fba
