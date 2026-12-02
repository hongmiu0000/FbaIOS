#include "skinstore.h"

#include <chrono>
#include <cstdio>
#include <set>

#include "../app/http.h"
#include "../app/json.h"
#include "../app/util.h"
#include "miniz.h"

namespace fba {

static std::string api(const std::string& cfg, const std::string& q) {
    auto t = std::chrono::system_clock::now().time_since_epoch().count();
    return cfg + (cfg.find('?') == std::string::npos ? "?" : "&") + q + "&t=" + std::to_string((long long)t);
}

static std::string safeName(std::string s) {
    std::string o;
    for (char c : s) if (c != '/' && c != '\\' && c != ':' && c != '*' && c != '?' && c != '"' && c != '<' && c != '>' && c != '|') o += c;
    while (!o.empty() && (o[0] == '.' || o[0] == ' ')) o.erase(0, 1);
    return trim(o);
}

SkinStore::~SkinStore() {
    if (lt_.joinable()) lt_.join();
    if (dt_.joinable()) dt_.join();
}

void SkinStore::setCacheDir(const std::string& d) {
    cache_ = d;
    makeDirs(joinPath(cache_, "prev"));
}

static std::vector<RemoteSkin> parseList(const std::string& body, std::string& err) {
    std::vector<RemoteSkin> out;
    Json j = Json::parse(body);
    if (j.type != Json::OBJ) { err = "máy chủ chưa hỗ trợ (cần cập nhật Apps Script)"; return out; }
    if (!j["error"].str().empty()) err = j["error"].str();
    auto& a = j["skins"];
    for (size_t i = 0; i < a.size(); ++i) {
        RemoteSkin s;
        s.name = safeName(a[i]["name"].str());
        s.zip = a[i]["zip"].str();
        s.preview = a[i]["preview"].str();
        s.t = a[i]["t"].i64();
        s.count = (int)a[i]["count"].i64();
        s.size = a[i]["zsize"].i64() > 0 ? a[i]["zsize"].i64() : a[i]["size"].i64();
        if (!s.name.empty() && (s.count > 0 || !s.zip.empty() || a[i]["files"].size())) out.push_back(s);
    }
    if (!out.empty()) err.clear();
    return out;
}

/** Danh sách lần trước (hiện ngay khi mở bảng, máy chủ chậm / lỗi vẫn có để xem). */
void SkinStore::loadCache() {
    if (cacheLoaded_ || cache_.empty()) return;
    cacheLoaded_ = true;
    std::string err;
    auto l = parseList(readFile(joinPath(cache_, "list.json")), err);
    std::lock_guard<std::mutex> lk(mu_);
    if (list_.empty()) list_ = l;
}

std::string SkinStore::previewPath(const std::string& name) {
    if (cache_.empty()) return "";
    std::string p = joinPath(joinPath(cache_, "prev"), safeName(name) + ".img");
    return fileSize(p) > 0 ? p : "";
}

/** Tải ảnh xem trước còn thiếu / đã đổi trên máy chủ (.ver = "idẢnh:t"); skin bị gỡ trên máy chủ => xoá ảnh. */
void SkinStore::fetchPreviews(const std::vector<RemoteSkin>& list) {
    if (cache_.empty()) return;
    std::string dir = joinPath(cache_, "prev");
    makeDirs(dir);
    std::set<std::string> keep;
    std::atomic<bool> no{false};
    for (auto& s : list) {
        std::string base = joinPath(dir, safeName(s.name));
        keep.insert(safeName(s.name) + ".img"); keep.insert(safeName(s.name) + ".ver");
        if (s.preview.empty()) continue;
        std::string ver = s.preview + ":" + std::to_string(s.t);
        if (trim(readFile(base + ".ver")) == ver && fileSize(base + ".img") > 0) continue;
        std::string err, ct, part = base + ".part";
        if (httpDownload(driveDirectUrl(s.preview), part, [](uint64_t, uint64_t) {}, no, err, ct) && fileSize(part) > 0 &&
            !startsWith(ct, "text/html")) {
            removeTree(base + ".img");
            renamePath(part, base + ".img");
            writeFile(base + ".ver", ver);
            ++prevSerial_;
        } else removeTree(part);   // lỗi: giữ ảnh cũ
    }
    for (auto& n : listDir(dir)) if (!keep.count(n)) removeTree(joinPath(dir, n));
}

void SkinStore::cleanZips(const std::string& d) {
    bool img = false;
    auto files = listDir(d);
    for (auto& n : files) if (endsWithI(n, ".png") || endsWithI(n, ".webp") || endsWithI(n, ".jpg")) { img = true; break; }
    if (!img) return;   // chưa bung (chỉ có zip): để nguyên
    for (auto& n : files) if (endsWithI(n, ".zip") && !isDir(joinPath(d, n))) removeTree(joinPath(d, n));
}

void SkinStore::refresh(const std::string& cfg) {
    loadCache();
    if (listing_.exchange(true)) return;
    if (lt_.joinable()) lt_.join();
    lt_ = std::thread([this, cfg] {
        std::string body, err;
        std::vector<RemoteSkin> out;
        if (httpGet(api(cfg, "action=skins"), body, err)) {
            out = parseList(body, err);
            if (!out.empty() && !cache_.empty()) writeFile(joinPath(cache_, "list.json"), body);
        }
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (!out.empty() || list_.empty()) list_ = out;
            listErr_ = err;
            listing_ = false;
        }
        fetchPreviews(out.empty() ? list() : out);
    });
}

std::vector<RemoteSkin> SkinStore::list() { std::lock_guard<std::mutex> lk(mu_); return list_; }
std::string SkinStore::listError() { std::lock_guard<std::mutex> lk(mu_); return listErr_; }
std::string SkinStore::busyName() { std::lock_guard<std::mutex> lk(mu_); return curName_; }

bool SkinStore::takeDone(std::string& name, std::string& err) {
    if (!done_.exchange(false)) return false;
    std::lock_guard<std::mutex> lk(mu_);
    name = doneName_; err = doneErr_;
    return true;
}

long long SkinStore::localStamp(const std::string& dir, const std::string& name) {
    return atoll(trim(readFile(joinPath(joinPath(dir, name), ".server"))).c_str());
}

static bool unzipFlat(const std::string& zip, const std::string& dst, std::string& err) {
    mz_zip_archive z{};
    if (!mz_zip_reader_init_file(&z, zip.c_str(), 0)) { err = "file nén lỗi"; return false; }
    int n = 0;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&z); ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory) continue;
        std::string nm = st.m_filename;
        size_t k = nm.find_last_of("/\\");
        if (k != std::string::npos) nm = nm.substr(k + 1);
        if (nm.empty() || nm[0] == '.') continue;
        if (!mz_zip_reader_extract_to_file(&z, i, joinPath(dst, nm).c_str(), 0)) { err = "không bung được " + nm; mz_zip_reader_end(&z); return false; }
        ++n;
    }
    mz_zip_reader_end(&z);
    if (!n) { err = "file nén trống"; return false; }
    return true;
}

void SkinStore::download(const std::string& cfg, const std::string& dir, const RemoteSkin& s) {
    if (dl_.exchange(true)) return;
    if (dt_.joinable()) dt_.join();
    { std::lock_guard<std::mutex> lk(mu_); curName_ = s.name; }
    pct_ = 0;
    dt_ = std::thread([this, cfg, dir, s] {
        std::string err;
        makeDirs(dir);
        std::string tmp = joinPath(dir, "." + s.name + ".part");
        removeTree(tmp);
        makeDirs(tmp);
        std::atomic<bool> no{false};
        std::string ct;
        bool ok = false;
        if (!s.zip.empty()) {
            std::string zf = joinPath(dir, "." + s.name + ".zip.part");
            uint64_t total = s.size > 0 ? (uint64_t)s.size : 0;
            ok = httpDownload(driveDirectUrl(s.zip), zf, [&](uint64_t d, uint64_t t) { uint64_t all = t ? t : total; if (all) pct_ = (int)(d * 90 / all); }, no, err, ct);
            if (ok && readHead(zf, 2) != "PK") { ok = false; err = "Drive từ chối tải (chưa chia sẻ công khai?)"; }
            if (ok) ok = unzipFlat(zf, tmp, err);
            removeTree(zf);
        } else {   // kiểu cũ: tải từng ảnh
            std::string body;
            if (httpGet(api(cfg, "action=skin&name=" + urlEncode(s.name)), body, err)) {
                Json j = Json::parse(body);
                auto& f = j["files"];
                if (j["found"].type != Json::BOOL || !j["found"].b || !f.size()) err = "máy chủ không còn skin này";
                else {
                    ok = true;
                    for (size_t i = 0; i < f.size() && ok; ++i) {
                        std::string nm = f[i]["name"].str();
                        size_t k = nm.find_last_of("/\\");
                        if (k != std::string::npos) nm = nm.substr(k + 1);
                        if (nm.empty() || nm[0] == '.') continue;
                        ok = httpDownload(driveDirectUrl(f[i]["id"].str()), joinPath(tmp, nm), [](uint64_t, uint64_t) {}, no, err, ct);
                        pct_ = (int)((i + 1) * 100 / f.size());
                    }
                }
            }
        }
        if (ok) {
            cleanZips(tmp);   // zip lồng trong bản nén => xoá sau khi bung
            writeFile(joinPath(tmp, ".server"), std::to_string(s.t));
            std::string dst = joinPath(dir, s.name), old = joinPath(dir, "." + s.name + ".old");
            removeTree(old);
            if (isDir(dst)) rename(dst.c_str(), old.c_str());
            if (rename(tmp.c_str(), dst.c_str()) != 0) { err = "không đổi tên được thư mục skin"; ok = false; rename(old.c_str(), dst.c_str()); }
            removeTree(old);
        }
        if (!ok) removeTree(tmp);
        pct_ = 100;
        std::lock_guard<std::mutex> lk(mu_);
        doneName_ = s.name; doneErr_ = ok ? "" : (err.empty() ? "lỗi không rõ" : err);
        done_ = true;
        dl_ = false;
    });
}

}  // namespace fba
