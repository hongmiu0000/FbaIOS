// BẢN VÁ tải ngầm từ Drive (giống Patches.kt): Apps Script ?action=patches => romdata/<zip>.dat, cheats/<driver>.ini,
// romindex.bin, thongbao.txt (+ lõi PC: cores/win64/fbneo_libretro.dll). Lưu ở <app>/patch. Mở app: tải (tối đa 1 lần / 10 phút).
// Có bản vá mới => bảng "Bản vá đã được áp dụng".
#pragma once
#include <atomic>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace fba {

class GameDb;
class Config;

class Patches {
public:
    ~Patches() { if (th_.joinable()) th_.join(); if (notesTh_.joinable()) notesTh_.join(); }
    void init(const std::string& baseDir, Config* cfg) { base_ = baseDir; cfg_ = cfg; }
    std::string dir() const;
    /** Chạy nền. force = bỏ qua giới hạn 2 giờ. */
    void sync(bool force = false);
    bool running() const { return running_.load(); }

    struct Notice { std::vector<std::string> games; std::string note; };
    /** Thông báo chưa xem (false = không có). */
    bool pendingNotice(const GameDb& db, Notice& out);
    void clearNotice();

    /** RomData vá cho zip `set` — chỉ khi zip (+ zip driver / gốc) có đủ file ghi trong .dat. "" = không có. */
    std::string datFor(const std::string& romDir, const std::string& set, const GameDb& db);
    std::string cheatDir() const;
    /** Lõi PC vá (rỗng = dùng lõi đi kèm). */
    std::string core() const;
    std::string fbaoCore() const;   // lõi FBAO đã vá (nếu có)
    /** Phiên bản app hiện tại (để bỏ lõi vá khi app đã kèm lõi mới hơn). */
    void setAppVersion(const std::string& v) { appVer_ = v; }
    /** App đã kèm lõi mới >= bản vá (corever.txt) => không dùng / tự xoá lõi vá. */
    bool coreSuperseded() const;
    /** Driver chỉ có trong lõi (không có trong games.tsv / romindex), khai trong patch/coredrivers.txt. Chữ thường. */
    std::set<std::string> coreDrivers() const;

    /** Kết quả lần sync gần nhất: -2 chưa chạy, -1 lỗi mạng, >= 0 số file thay đổi. */
    int lastResult() const { return lastResult_.load(); }

    // ---- nội dung bảng "Bản vá lỗi" (trang BanVa trên Sheet, ?action=patchnotes) ----
    struct Note { std::string title, text; };
    enum NotesState { NOTES_NONE, NOTES_LOADING, NOTES_OK, NOTES_FAIL };
    /** Tải nền nội dung trang BanVa (lỗi mạng => giữ nội dung lưu lần trước). */
    void fetchNotes();
    NotesState notesState() const { return notesState_.load(); }
    /** Nội dung hiện có (bản mới tải, hoặc bản lưu lần trước). hasCache = đã từng tải được. */
    std::vector<Note> notes(bool* hasCache = nullptr);

private:
    int syncNow();
    std::string base_;
    Config* cfg_ = nullptr;
    std::string appVer_;
    std::thread th_;
    std::atomic<bool> running_{false};
    std::atomic<int> lastResult_{-2};
    std::thread notesTh_;
    std::atomic<NotesState> notesState_{NOTES_NONE};
    std::mutex notesMu_;
};

}  // namespace fba
