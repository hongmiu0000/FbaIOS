#include "selfupdate.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <thread>

#include "http.h"
#include "util.h"

#ifdef _WIN32
#include <windows.h>
#include "../core/plat.h"
#else
#include <unistd.h>
#endif

namespace fba {
namespace SelfUpdate {

namespace {
const char* DONE_FILE = "update_done.txt";
const char* EXE = "FbaOnline.exe";

/** File / thư mục của người dùng: không bao giờ ghi đè dù zip có chứa. */
bool userData(const std::string& rel) {
    std::string l = lower(rel);
    static const char* dirs[] = {"roms/", "saves/", "cache/", "patch/", "system/", "repack/", "screenshots/"};
    for (auto* d : dirs) if (startsWith(l, d)) return true;
    if (l.find('/') == std::string::npos) {
        if (l == "fbapc.ini" || l == "fbapc_log.txt" || l == "patchnotes.json" || l == DONE_FILE) return true;
        if (endsWithI(l, ".zip")) return true;   // zip cập nhật cũ để cạnh exe
    }
    return false;
}

/** Xoá *.old (bản cũ đã thay) trong thư mục app và thư mục con không phải dữ liệu người dùng. */
void cleanOld(const std::string& dir, const std::string& rel, int depth) {
    for (auto& n : listDir(dir)) {
        std::string p = joinPath(dir, n), r = rel.empty() ? n : rel + "/" + n;
        if (isDir(p)) { if (depth < 3 && !userData(r + "/")) cleanOld(p, r, depth + 1); }
        else if (endsWithI(n, ".fbaold")) removeTree(p);
    }
}
}  // namespace

State& state() { static State s; return s; }

std::string installZip(const std::string& baseDir, const std::string& zipPath, const std::string& version, const std::vector<std::string>& notes) {
    std::vector<std::pair<std::string, std::string>> files;
    if (!zipReadAll(zipPath, files, true) || files.empty()) return "File tải về không phải zip hợp lệ.";
    // zip có thể bọc trong 1 thư mục (FbaOnlinePC/...) hoặc để file ngay ở gốc
    std::string prefix;
    for (auto& f : files) {
        std::string n = f.first;
        std::replace(n.begin(), n.end(), '\\', '/');
        if (lower(n.substr(n.find_last_of('/') + 1)) == lower(EXE)) { prefix = n.substr(0, n.size() - strlen(EXE)); break; }
    }
    bool hasExe = false;
    for (auto& f : files) { std::string n = f.first; std::replace(n.begin(), n.end(), '\\', '/'); if (lower(n) == lower(prefix + EXE)) hasExe = true; }
    if (!hasExe) return "Trong file zip không có FbaOnline.exe.";
    // 1) đổi tên file cũ => *.fbaold, ghi file mới; lỗi giữa chừng => trả lại như cũ
    std::vector<std::pair<std::string, std::string>> moved;   // (đích, bản cũ)
    std::vector<std::string> created;
    std::string err;
    for (auto& f : files) {
        std::string n = f.first;
        std::replace(n.begin(), n.end(), '\\', '/');
        if (n.empty() || n.back() == '/' || !startsWith(n, prefix)) continue;
        std::string rel = n.substr(prefix.size());
        if (rel.empty() || rel.find("..") != std::string::npos || rel[0] == '/' || userData(rel)) continue;
        std::string dst = joinPath(baseDir, rel);
#ifdef _WIN32
        std::replace(dst.begin(), dst.end(), '/', '\\');
#endif
        size_t k = dst.find_last_of("/\\");
        if (k != std::string::npos) makeDirs(dst.substr(0, k));
        if (fileExists(dst)) {
            if (readFile(dst) == f.second) continue;   // y hệt => bỏ qua
            std::string old = dst + ".fbaold";
            removeTree(old);
            if (!renamePath(dst, old)) { err = "Không thay được " + rel + " (file đang được dùng?)"; break; }
            moved.push_back({dst, old});
        } else created.push_back(dst);
        if (!writeFile(dst, f.second)) { err = "Không ghi được " + rel + " (thiếu quyền ghi / ổ đầy?)"; break; }
    }
    if (!err.empty()) {
        for (auto& c : created) removeTree(c);
        for (auto it = moved.rbegin(); it != moved.rend(); ++it) { removeTree(it->first); renamePath(it->second, it->first); }
        return err;
    }
    std::string done = version + "\n";
    for (auto& n : notes) done += n + "\n";
    writeFile(joinPath(baseDir, DONE_FILE), done);
    return "";
}

void start(const std::string& baseDir, const std::string& zipUrl, const std::string& version, const std::vector<std::string>& notes) {
    State& s = state();
    int expect = IDLE;
    if (!s.phase.compare_exchange_strong(expect, DOWNLOADING)) {
        expect = FAILED;
        if (!s.phase.compare_exchange_strong(expect, DOWNLOADING)) return;
    }
    s.got = 0; s.total = 0; s.cancel = false;
    { std::lock_guard<std::mutex> lk(s.mu); s.err.clear(); }
    std::thread([baseDir, zipUrl, version, notes] {
        State& st = state();
        std::string tmp = joinPath(baseDir, "cache");
        makeDirs(tmp);
        std::string part = joinPath(tmp, "FbaOnlinePC_update.part");
        std::string err, ct;
        std::string url = zipUrl.find("drive.google.com") != std::string::npos || zipUrl.find("docs.google.com") != std::string::npos
                              ? driveDirectUrl(zipUrl) : zipUrl;
        bool ok = httpDownload(url, part, [&](uint64_t g, uint64_t t) { st.got = g; st.total = t; }, st.cancel, err, ct);
        if (ok && lower(ct).find("text/html") != std::string::npos) { ok = false; err = "Link tải trả về trang web, không phải file zip (kiểm tra quyền chia sẻ \"Bất kỳ ai có đường liên kết\")."; }
        if (ok && readHead(part, 2) != "PK") { ok = false; err = "File tải về không phải zip."; }
        if (ok) {
            st.phase = INSTALLING;
            err = installZip(baseDir, part, version, notes);
            ok = err.empty();
        } else if (err.empty()) err = st.cancel ? "Đã huỷ." : "Tải không thành công.";
        removeTree(part);
        { std::lock_guard<std::mutex> lk(st.mu); st.err = err; }
        st.phase = ok ? READY : FAILED;
    }).detach();
}

bool finishPending(const std::string& baseDir, std::string& version, std::vector<std::string>& notes) {
    cleanOld(baseDir, "", 0);
    std::string f = joinPath(baseDir, DONE_FILE);
    if (!fileExists(f)) return false;
    auto lines = split(readFile(f), '\n');
    removeTree(f);
    version.clear(); notes.clear();
    for (size_t i = 0; i < lines.size(); ++i) {
        std::string t = trim(lines[i]);
        if (t.empty()) continue;
        if (version.empty()) version = t; else notes.push_back(t);
    }
    return !version.empty();
}

bool relaunch(const std::string& baseDir) {
#ifdef _WIN32
    std::wstring exe = plat_widen(joinPath(baseDir, EXE));
    std::wstring cmd = L"\"" + exe + L"\"";
    STARTUPINFOW si{}; si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, plat_widen(baseDir).c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
#else
    std::string exe = joinPath(baseDir, EXE);
    if (!fileExists(exe)) exe = joinPath(baseDir, "FbaOnline");
    pid_t p = fork();
    if (p == 0) { if (chdir(baseDir.c_str()) != 0) _exit(1); execl(exe.c_str(), exe.c_str(), (char*)nullptr); _exit(1); }
    return p > 0;
#endif
}

}  // namespace SelfUpdate
}  // namespace fba
