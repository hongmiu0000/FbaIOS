// Bản chạy thử giao diện iOS trên Linux (FBA_IOS_SIM): thay cho ios_plat.mm.
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>

#include "../app/http.h"
#include "../app/util.h"

namespace fba {
std::string exeDir() { const char* e = getenv("FBA_SIM_BUNDLE"); return e ? e : "."; }
std::string docsDir() { const char* e = getenv("FBA_SIM_DOCS"); return e ? e : "./docs"; }
bool httpGet(const std::string& url, std::string& body, std::string& err) {
    std::string cmd = "curl -sSL -A FBAOnline --max-time 30 '" + url + "'";
    FILE* p = popen(cmd.c_str(), "r");
    if (!p) { err = "curl"; return false; }
    char buf[16384]; size_t n; body.clear();
    while ((n = fread(buf, 1, sizeof buf, p)) > 0) body.append(buf, n);
    return pclose(p) == 0;
}
bool httpDownload(const std::string& url, const std::string& path, const std::function<void(uint64_t, uint64_t)>& progress,
                  const std::atomic<bool>& cancel, std::string& err, std::string& ctype) {
    std::string cmd = "curl -sSL -A FBAOnline -o '" + path + "' '" + url + "'";
    (void)progress; (void)cancel; ctype = "application/octet-stream";
    if (system(cmd.c_str()) != 0) { err = "curl"; return false; }
    return true;
}
void iosOpenUrl(const std::string& url) { fprintf(stderr, "[sim] open %s\n", url.c_str()); }
void iosKeepAwake(bool on) { fprintf(stderr, "[sim] keepAwake %d\n", (int)on); }
void iosSafeInsets(float& top, float& left, float& bottom, float& right) {
    top = getenv("FBA_SIM_SAFE_TOP") ? (float)atof(getenv("FBA_SIM_SAFE_TOP")) : 0;
    left = right = 0;
    bottom = getenv("FBA_SIM_SAFE_BOTTOM") ? (float)atof(getenv("FBA_SIM_SAFE_BOTTOM")) : 0;
}
void iosSetOrientation(int mode) { fprintf(stderr, "[sim] orientation %d\n", mode); }
}  // namespace fba
