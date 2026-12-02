// Lớp tương thích Windows / Linux cho engine + netplay (dùng chung mã với bản Android).
#pragma once
#include <cstdint>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <sys/types.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#ifndef MSG_DONTWAIT
#define MSG_DONTWAIT 0
#endif
#define SHUT_RDWR SD_BOTH
#define RTLD_NOW 0
#define RTLD_LOCAL 0
inline int sock_close(int s) { return closesocket((SOCKET)s); }
inline void sock_rcv_timeout(int s, int ms) { DWORD t = (DWORD)ms; setsockopt((SOCKET)s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&t, sizeof(t)); }
std::wstring plat_widen(const std::string& s);
void* dlopen(const char* path, int);
void* dlsym(void* h, const char* name);
int dlclose(void* h);
const char* dlerror();
#else
#include <dlfcn.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL   // macOS / iOS không có cờ này: main() bỏ qua SIGPIPE thay thế
#define MSG_NOSIGNAL 0
#endif
inline int sock_close(int s) { return ::close(s); }
inline void sock_rcv_timeout(int s, int ms) { timeval tv{ms / 1000, (ms % 1000) * 1000}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)); }
#endif
