#include "http.h"
#include "util.h"

#include <cstdio>
#include <cstring>
#include <regex>

#ifdef _WIN32
#include "../core/plat.h"
#include <winhttp.h>
#endif

namespace fba {

std::string urlEncode(const std::string& s) {
    std::string o;
    char b[4];
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { snprintf(b, sizeof b, "%%%02X", c); o += b; }
    }
    return o;
}

std::string driveDirectUrl(const std::string& in) {
    std::string t;
    for (char c : in) if (!isspace((unsigned char)c)) t += c;
    std::smatch m;
    std::string id;
    if (std::regex_search(t, m, std::regex("/d/([A-Za-z0-9_-]{10,})"))) id = m[1];
    else if (std::regex_search(t, m, std::regex("[?&]id=([A-Za-z0-9_-]{10,})"))) id = m[1];
    else if (std::regex_match(t, std::regex("[A-Za-z0-9_-]{20,}"))) id = t;
    if (!id.empty()) return "https://drive.usercontent.google.com/download?id=" + id + "&export=download&confirm=t";
    return t;
}

std::string jsonValue(const std::string& j, const std::string& key) {
    std::string k = "\"" + key + "\"";
    size_t p = j.find(k);
    if (p == std::string::npos) return "";
    p = j.find(':', p + k.size());
    if (p == std::string::npos) return "";
    ++p;
    while (p < j.size() && isspace((unsigned char)j[p])) ++p;
    if (p < j.size() && j[p] == '"') {
        std::string v;
        for (++p; p < j.size() && j[p] != '"'; ++p) {
            if (j[p] == '\\' && p + 1 < j.size()) { ++p; v += j[p] == 'n' ? '\n' : j[p]; }
            else v += j[p];
        }
        return v;
    }
    size_t e = j.find_first_of(",}]", p);
    return trim(j.substr(p, e == std::string::npos ? std::string::npos : e - p));
}

#ifdef _WIN32
// ---------------------------------------------------------------- WinHTTP
namespace {
struct H { HINTERNET h = nullptr; ~H() { if (h) WinHttpCloseHandle(h); } };

bool openRequest(const std::string& url, H& ses, H& con, H& req, std::string& err, uint64_t& total, std::string& ctype) {
    std::wstring wu = plat_widen(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof uc;
    wchar_t host[256], path[4096];
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 4096;
    wchar_t extra[4096]; uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 4096;
    if (!WinHttpCrackUrl(wu.c_str(), 0, 0, &uc)) { err = "Địa chỉ không hợp lệ"; return false; }
    std::wstring p = std::wstring(path, uc.dwUrlPathLength) + std::wstring(extra, uc.dwExtraInfoLength);
    ses.h = WinHttpOpen(L"FBAOnline", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses.h) ses.h = WinHttpOpen(L"FBAOnline", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses.h) { err = "Không mở được kết nối mạng"; return false; }
    WinHttpSetTimeouts(ses.h, 10000, 10000, 15000, 30000);
    con.h = WinHttpConnect(ses.h, std::wstring(host, uc.dwHostNameLength).c_str(), uc.nPort, 0);
    if (!con.h) { err = "Không kết nối được máy chủ"; return false; }
    req.h = WinHttpOpenRequest(con.h, L"GET", p.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                               uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!req.h) { err = "Không tạo được yêu cầu"; return false; }
    if (!WinHttpSendRequest(req.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(req.h, nullptr)) {
        err = "Lỗi mạng (" + std::to_string(GetLastError()) + ")"; return false;
    }
    DWORD code = 0, sz = sizeof code;
    WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &sz, nullptr);
    if (code >= 400) { err = "Máy chủ trả lỗi " + std::to_string(code); return false; }
    wchar_t ct[256]; DWORD cl = sizeof ct;
    if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_CONTENT_TYPE, nullptr, ct, &cl, nullptr)) {
        for (DWORD i = 0; i < cl / 2; ++i) ctype += (char)ct[i];
    }
    wchar_t len[64]; DWORD ll = sizeof len;
    total = 0;
    if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_CONTENT_LENGTH, nullptr, len, &ll, nullptr)) total = _wcstoui64(len, nullptr, 10);
    return true;
}
}  // namespace

bool httpGet(const std::string& url, std::string& body, std::string& err) {
    H ses, con, req; uint64_t total; std::string ct;
    if (!openRequest(url, ses, con, req, err, total, ct)) return false;
    body.clear();
    char buf[16384]; DWORD n = 0;
    while (WinHttpReadData(req.h, buf, sizeof buf, &n) && n > 0) body.append(buf, n);
    return true;
}

bool httpDownload(const std::string& url, const std::string& path, const std::function<void(uint64_t, uint64_t)>& progress,
                  const std::atomic<bool>& cancel, std::string& err, std::string& ctype) {
    H ses, con, req; uint64_t total = 0;
    if (!openRequest(url, ses, con, req, err, total, ctype)) return false;
    FILE* f = _wfopen(plat_widen(path).c_str(), L"wb");
    if (!f) { err = "Không ghi được file " + path; return false; }
    std::vector<char> buf(1 << 16);
    uint64_t done = 0; DWORD n = 0;
    bool ok = true;
    while (true) {
        if (cancel.load()) { err = "Đã huỷ"; ok = false; break; }
        if (!WinHttpReadData(req.h, buf.data(), (DWORD)buf.size(), &n)) { err = "Mất kết nối khi đang tải"; ok = false; break; }
        if (n == 0) break;
        if (fwrite(buf.data(), 1, n, f) != n) { err = "Hết chỗ trống trên ổ đĩa"; ok = false; break; }
        done += n;
        progress(done, total);
    }
    fclose(f);
    return ok;
}
#elif !defined(FBA_IOS)   // iOS: NSURLSession trong src/ios/ios_plat.mm
// ---------------------------------------------------------------- Linux: gọi curl (bản thử nghiệm)
bool httpGet(const std::string& url, std::string& body, std::string& err) {
    std::string cmd = "curl -sSL -A FBAOnline --max-time 30 '" + url + "'";
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) { err = "Không chạy được curl"; return false; }
    char buf[16384]; size_t n;
    body.clear();
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) body.append(buf, n);
    int rc = pclose(p);
    if (rc != 0) { err = "Lỗi mạng"; return false; }
    return true;
}

bool httpDownload(const std::string& url, const std::string& path, const std::function<void(uint64_t, uint64_t)>& progress,
                  const std::atomic<bool>& cancel, std::string& err, std::string& ctype) {
    std::string cmd = "curl -sSL -A FBAOnline '" + url + "'";
    FILE* p = popen(cmd.c_str(), "r");
    FILE* f = fopen(path.c_str(), "wb");
    if (!p || !f) { if (p) pclose(p); if (f) fclose(f); err = "Không tải được"; return false; }
    char buf[65536]; size_t n; uint64_t done = 0;
    bool ok = true;
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) {
        if (cancel.load()) { err = "Đã huỷ"; ok = false; break; }
        fwrite(buf, 1, n, f); done += n; progress(done, 0);
    }
    fclose(f);
    if (pclose(p) != 0 && ok) { err = "Lỗi mạng"; ok = false; }
    ctype = "application/octet-stream";
    return ok;
}
#endif

}  // namespace fba
