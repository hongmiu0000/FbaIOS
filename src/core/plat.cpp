#include "plat.h"
#ifdef _WIN32
#include <cstdio>
static thread_local std::string g_dlerr;
std::wstring plat_widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
void* dlopen(const char* path, int) {
    HMODULE h = LoadLibraryW(plat_widen(path).c_str());
    if (!h) { char b[64]; snprintf(b, sizeof b, "LoadLibrary lỗi %lu", (unsigned long)GetLastError()); g_dlerr = b; }
    return (void*)h;
}
void* dlsym(void* h, const char* name) { return (void*)GetProcAddress((HMODULE)h, name); }
int dlclose(void* h) { return FreeLibrary((HMODULE)h) ? 0 : -1; }
const char* dlerror() { return g_dlerr.empty() ? nullptr : g_dlerr.c_str(); }
#endif
