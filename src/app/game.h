// Một ván chơi: nạp lõi + ROM (driver gốc / chạy dưới tên driver / RomData của chủ phòng), phím, online.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "lobby.h"
#include "room.h"

namespace fba {

// Nút logic (giống Btn bên Android)
enum Btn { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_COIN, B_START, B_A, B_B, B_C, B_D, B_E, B_F, B_COUNT };
/** Nút bắn 7, 8 (chỉ PS1: L2 / R2 — giống Btn G H Android). Đặt sau B_COUNT để không đổi phím bàn phím / bit cũ. */
enum { B_G = B_COUNT, B_H = B_COUNT + 1 };

struct CoreOpt {
    std::string key, desc, category, current, info;
    bool visible = true;
    std::vector<std::pair<std::string, std::string>> values;
    std::string labelOf(const std::string& v) const { for (auto& p : values) if (p.first == v) return p.second; return v; }
};
std::vector<CoreOpt> parseOptions(const std::string& s);

class Game {
public:
    struct Paths { std::string core, system, saves, romDir, patchCheats, openborCore, nesCore, snesCore, ps1Core, coreFbao; };
    /** dat: "" = driver gốc, "//@alias:<drv>" = chạy dưới tên driver, khác = RomData. cheatIni: cheat của chủ phòng (nếu có). */
    std::string load(const Paths& p, const std::string& set, const std::string& dat, const std::string& cheatIni, bool online, bool paused = false);
    void stop();
    /** Game OpenBOR (.pak, lõi AnyBOR — bản iOS): chơi một mình, 4 nút Đánh / Nhảy / Chiêu / Đòn 2 như Android. */
    std::string loadPak(const Paths& p, const std::string& pakPath, const std::string& overrides = "");
    bool pak() const { return pak_; }
    /** Game NES (lõi fceumm) / SNES (lõi snes9x) / PS1 (PCSX ReARMed) — bản iOS, chơi một mình. sys = SYS_NES / SYS_SNES / SYS_PS1 (gamedb.h).
     *  romPath: file ROM (đã giải nén nếu nằm trong zip). set: tên hiển thị / tên ô lưu. */
    std::string loadConsole(const Paths& p, int sys, const std::string& romPath, const std::string& set, const std::string& extraOpts = "");
    /** 0 = arcade / OpenBOR, 1 = NES, 2 = SNES, 3 = PS1. */
    int consoleSys() const { return sys_; }
    /** Bản vá IPS chọn cho lần nạp tới (chỉ chơi một mình): thư mục chứa .dat/.ips + tên file .dat được chọn. */
    void setIps(const std::vector<std::string>& dirs, const std::vector<std::string>& selected) { ipsDirs_ = dirs; ipsSel_ = selected; }
    /** Zip thay cho <set>.zip ở lần nạp tới (zip đã tách / ghép bởi RomMatch::repack). */
    void setZipOverride(const std::string& z) { zipOverride_ = z; }
    /** Danh sách game FBNeo (để biết zip game gốc / BIOS cần cho thư mục chạy tạm). */
    void setDb(const class GameDb* d) { db_ = d; }
    bool loaded() const { return loaded_; }

    std::string set() const { return set_; }
    std::string fingerprint() const { return fingerprint_; }
    int fireCount() const { return (int)fireIds_.size(); }
    std::vector<std::string> fireNames() const { return fireNames_; }
    int playerCount() const { return players_; }

    /** Phím logic (bit Btn) => phím RetroPad của lõi. */
    uint32_t toRetro(uint32_t logical) const;
    void setInput(uint32_t logical);
    /** Phím 4 người chơi (chơi một mình: cổng 1..4; online: gộp hết vào người chơi của máy này). */
    void setInputs(const uint32_t logical[4]);

    // ---- online ----
    bool netStart(int fd, const GoInfo& go);
    bool netActive() const { return netActive_; }
    int netSlot() const { return netSlot_; }
    /** Chủ phòng: gửi toàn bộ DIP + cheat hiện tại (kèm @reset / @service nếu cần). */
    void sendNetOptions(bool reset = false, bool service = false);
    void setGameOption(const std::string& key, const std::string& value);
    /** Gói tin phòng (tên người chơi) lấy từ engine. */
    void pollNet();
    /** Gửi gói tin lên máy chủ qua kết nối đang chơi (chat phòng, mời, xin ảnh…). */
    void netSend(int type, const std::vector<uint8_t>& p);
    void stopNet();
    /** Online: kênh mạng (slot máy chủ) c điều khiển PL(pmap[c]+1); chủ phòng quyết định, gửi kèm "@pmap". */
    int pmap[4] = {0, 1, 2, 3};
    int plOf(int ch) const { return ch >= 0 && ch < 4 ? pmap[ch] : ch; }
    int chOfPl(int p) const { for (int c = 0; c < 4; ++c) if (pmap[c] == p) return c; return p; }
    /** Nhảy sang PL trống kế tiếp (PL2 có người thì sang PL3…). Trả về thông báo lỗi, rỗng = đã gửi yêu cầu. */
    std::string requestSlotSwitch();
    std::string netNames[4], netAvatars[4], netCode;
    int netPings[4] = {-1, -1, -1, -1};
    std::vector<std::string> netSpecs;
    GoInfo go;                          // thông tin GO (cổng UDP, token cho voice)
    std::string notice;                 // thông báo ngắn mới nhất (chủ phòng đổi DIP, người vào / ra…)
    std::vector<ChatMsg> chatIn;        // tin chat phòng mới (app lấy rồi xoá)
    std::vector<UserItem> usersIn;      // danh sách người ở sảnh (trả lời USERS_REQ)
    bool usersArrived = false;
    std::vector<std::pair<std::string, std::string>> avatarsIn;   // ảnh đại diện về qua kết nối phòng
    std::string netError;               // máy chủ báo lỗi / đóng phòng

private:
    void buildButtons();
    int slotTarget(int ch) const;
    void hostSwitchSlot(int ch);
    void onPmapChanged(const int* old);
    bool loaded_ = false, netActive_ = false, pak_ = false;
    int sys_ = 0;
    int netSlot_ = -1, players_ = 2;
    std::string set_, fingerprint_;
    std::vector<int> fireIds_;
    std::vector<std::string> fireNames_;
    std::vector<std::pair<std::string, std::string>> hostOpts_;
    std::vector<std::string> ipsDirs_, ipsSel_;
    std::string zipOverride_, runDir_;
    const class GameDb* db_ = nullptr;
};

}  // namespace fba
