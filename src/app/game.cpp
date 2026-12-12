#include "game.h"
#include "../core/engine.h"
#include "util.h"
#include "gamedb.h"
#include "romcloud.h"
#include "fbao.h"

#include <algorithm>
#include <cstring>
#include <regex>
#include <set>

namespace fba {

static const char* ALIAS_TAG = "//@alias:";
// Bit RetroPad
enum { RP_B = 0, RP_Y = 1, RP_SELECT = 2, RP_START = 3, RP_UP = 4, RP_DOWN = 5, RP_LEFT = 6, RP_RIGHT = 7,
       RP_A = 8, RP_X = 9, RP_L = 10, RP_R = 11, RP_L2 = 12, RP_R2 = 13, RP_R3 = 15 };
static const int DEFAULT_FIRE[6] = {RP_B, RP_A, RP_Y, RP_X, RP_R, RP_L};

std::vector<CoreOpt> parseOptions(const std::string& s) {
    std::vector<CoreOpt> out;
    for (auto& line : split(s, '\n')) {
        auto f = split(line, '\x1f');
        if (f.size() < 7) continue;
        CoreOpt o;
        o.key = f[0]; o.desc = f[1]; o.category = f[2]; o.current = f[3]; o.visible = f[4] == "1"; o.info = f[5];
        if (!f[6].empty()) for (auto& v : split(f[6], '\x1d')) {
            auto kv = split(v, '\x1e');
            o.values.push_back({kv[0], kv.size() > 1 ? kv[1] : kv[0]});
        }
        out.push_back(o);
    }
    return out;
}

// Chuẩn bị thư mục chạy riêng (cạnh thư mục ROM để liên kết cứng được): mọi zip của thư mục game + file cần thêm.
/**
 * Thư mục chạy tạm (ẩn) <thư mục ROM>/.fbapc_run: lõi FBNeo chỉ tìm ROM theo TÊN DRIVER cạnh file được nạp,
 * nên bản hack / zip đổi tên phải được "đặt tên lại" ở đây. Chỉ tạo liên kết cứng (không tốn dung lượng) tới đúng
 * các zip cần (zip của bạn, game gốc, BIOS) — xoá ngay khi thoát game.
 */
static std::string prepareRunDir(const std::string& romDir, const std::vector<std::string>& need) {
    std::string run = joinPath(romDir, ".fbapc_run");
    removeTree(run);
    makeDirs(run);
    hidePath(run);
    removeTree(joinPath(romDir, ".fbapc_merge"));   // thư mục cũ của bản 1.0.0 (nay để trong thư mục app)
    std::set<std::string> want;
    for (auto& n : need) if (!n.empty()) want.insert(lower(n) + ".zip");
    for (auto& n : listDir(romDir))
        if (want.count(lower(n))) linkOrCopy(joinPath(romDir, n), joinPath(run, n));
    return run;
}

/**
 * Làm sạch file cheat .ini trước khi đưa cho lõi (giống Library.safeCheatIni bên Android): lõi FBNeo (ConfigParseFile)
 * SẬP nếu có dòng trống / dòng lạ TRƯỚC dòng "cheat" đầu tiên (ghi vào pCurrentCheat còn NULL) — 569 / 5965 file cheat
 * đi kèm bị vậy (vd kovplus.ini, kof98n.ini). Bỏ mọi dòng trước "cheat" đầu tiên (trừ chú thích //), bỏ "include",
 * bỏ BOM, UTF-16 -> UTF-8. Không có cheat nào => "" (không dùng).
 */
static std::string safeCheatIni(std::string b) {
    auto u16 = [](const std::string& s, size_t off, bool be) {
        std::string o;
        for (size_t i = off; i + 1 < s.size(); i += 2) {
            unsigned c = be ? ((unsigned char)s[i] << 8 | (unsigned char)s[i + 1]) : ((unsigned char)s[i] | (unsigned char)s[i + 1] << 8);
            if (c >= 0xD800 && c <= 0xDBFF && i + 3 < s.size()) {
                unsigned d = be ? ((unsigned char)s[i + 2] << 8 | (unsigned char)s[i + 3]) : ((unsigned char)s[i + 2] | (unsigned char)s[i + 3] << 8);
                c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i += 2;
            }
            if (c < 0x80) o += (char)c;
            else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
            else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
            else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
        }
        return o;
    };
    if (b.size() >= 2 && (unsigned char)b[0] == 0xFF && (unsigned char)b[1] == 0xFE) b = u16(b, 2, false);
    else if (b.size() >= 2 && (unsigned char)b[0] == 0xFE && (unsigned char)b[1] == 0xFF) b = u16(b, 2, true);
    std::string out;
    bool started = false;
    int cheats = 0;
    size_t i = 0;
    while (i <= b.size()) {
        size_t j = b.find('\n', i);
        if (j == std::string::npos) j = b.size();
        size_t st = i, en = j;
        if (en > st && b[en - 1] == '\r') en--;
        while (en - st >= 3 && (unsigned char)b[st] == 0xEF && (unsigned char)b[st + 1] == 0xBB && (unsigned char)b[st + 2] == 0xBF) st += 3;
        size_t k = st;
        while (k < en && (b[k] == ' ' || b[k] == '\t')) k++;
        auto sw = [&](const char* w) { size_t n = strlen(w); return en - k >= n && b.compare(k, n, w) == 0; };
        bool isComment = sw("//"), isCheat = sw("cheat"), isInclude = sw("include");
        if (isCheat) { started = true; cheats++; }
        if (!isInclude && (started || isComment)) { out.append(b, st, en - st); out += '\n'; }
        i = j + 1;
    }
    return cheats ? out : "";
}

/** Zip game gốc + BIOS của driver (theo danh sách FBNeo). */
static std::vector<std::string> runZips(const GameDb* db, const std::string& drv) {
    if (db && db->has(drv)) return neededZips(*db, drv);
    std::string s = lower(drv);
    if (Fbao::isCoreOnly(s)) return {drv, "pgm"};
    return {drv};
}

/** kovfbaob4 cần BIOS riêng kovfbaob4_bios.bin (đặt trong thư mục ROM) => chép vào thư mục system của lõi (giống Android). */
static std::string prepareKovfbaob4Bios(const Game::Paths& p) {
    std::string src = joinPath(p.romDir, "kovfbaob4_bios.bin");
    std::string how = "Chép BIOS kovfbaob4 vào " + src + " (cùng thư mục ROM).";
    std::string b = readFile(src);
    if (b.empty()) return "Không tìm thấy hoặc không đọc được BIOS.\n" + how;
    if (b.size() != 0x80000 || crc32Update(0, b.data(), b.size()) != 0x52327cc6u) return "BIOS không hợp lệ: cần 524288 byte, CRC32 52327cc6.\n" + how;
    std::string dst = joinPath(p.system, "kovfbaob4_bios.bin");
    if (readFile(dst) != b && !writeFile(dst, b)) return "Không chép được BIOS vào " + dst;
    return "";
}

std::string Game::load(const Paths& pIn, const std::string& set, const std::string& datIn, const std::string& cheatIni, bool online, bool paused) {
    stop();
    set_ = set;
    // bản FBAO: lõi riêng (framework fbao_libretro có khoá IGW), thư mục lưu riêng, chỉ chơi một mình (giống GameActivity bên Android)
    Paths p = pIn;
    if (Fbao::isSet(set)) {
        if (online) return "Bản FBAO thử nghiệm chỉ hỗ trợ chơi một mình (giống app điện thoại).";
        p.core = pIn.coreFbao;   // lõi FBAO kèm app
        if (p.core.empty() || !fileExists(p.core)) return "Thiếu lõi FBAO: " + p.core + "\n(Hãy cập nhật bản .ipa mới có lõi FBAO.)";
        std::string sub = Fbao::saveSub(set);
        if (!sub.empty()) p.saves = joinPath(pIn.saves, sub);
        if (Fbao::lowerAscii(set) == "kovfbaob4") { std::string e = prepareKovfbaob4Bios(p); if (!e.empty()) return e; }
    }
    std::string zip = joinPath(p.romDir, set + ".zip");
    if (!fileExists(zip)) return "Không tìm thấy " + zip;
    std::string dat = datIn;
    // cheat: thư mục system/fbneo/cheats (lõi đọc <driver>.ini)
    std::string fb = joinPath(p.system, "fbneo");
    std::string cheats = joinPath(fb, "cheats");
    removeTree(cheats);
    makeDirs(cheats);
    makeDirs(p.saves);
    std::string drv = set;
    if (startsWith(dat, ALIAS_TAG)) drv = trim(dat.substr(strlen(ALIAS_TAG)));
    else if (!dat.empty()) {
        std::smatch m;
        static const std::regex re("DrvName\\s*[:=]\\s*(\\S+)", std::regex::icase);
        if (std::regex_search(dat, m, re)) drv = m[1].str();
    }
    std::string ini = cheatIni;
    if (ini.empty() && !online) {   // chơi một mình: cheat trong thư mục cheats cạnh ROM / cạnh app
        for (auto& d : {joinPath(p.romDir, "cheats"), joinPath(exeDir(), "cheats"), p.patchCheats}) {
            if (d.empty()) continue;
            std::string s = readFile(joinPath(d, set + ".ini"));
            if (s.empty()) s = readFile(joinPath(d, drv + ".ini"));
            if (!s.empty()) { ini = s; break; }
        }
    }
    if (!ini.empty()) ini = safeCheatIni(ini);   // file cheat lỗi định dạng làm lõi sập ngay khi nạp game
    if (!ini.empty()) {
        writeFile(joinPath(cheats, set + ".ini"), ini);
        if (drv != set) writeFile(joinPath(cheats, drv + ".ini"), ini);
    }

    // IPS: dựng lại system/fbneo/ips/<driver>/ chỉ gồm các bản vá được chọn (+ mọi file .ips đi kèm)
    std::string ipsRoot = joinPath(fb, "ips");
    removeTree(ipsRoot);
    makeDirs(ipsRoot);
    std::vector<std::string> ipsSel = online ? std::vector<std::string>{} : ipsSel_;
    ipsSel_.clear();
    if (!ipsSel.empty()) {
        std::string dst = joinPath(ipsRoot, drv);
        makeDirs(dst);
        for (auto& d : ipsDirs_)
            for (auto& n : listDir(d)) {
                std::string out = joinPath(dst, n);
                if (fileExists(out)) continue;
                bool isDat = endsWithI(n, ".dat");
                if (!isDat || std::find(ipsSel.begin(), ipsSel.end(), n) != ipsSel.end()) linkOrCopy(joinPath(d, n), out);
            }
    }

    std::string loadPath = zip;
    const std::string* fpDat = nullptr;
    std::string over = zipOverride_;
    zipOverride_.clear();
    if (startsWith(dat, ALIAS_TAG)) {
        auto need = runZips(db_, drv);
        need.erase(std::remove(need.begin(), need.end(), drv), need.end());
        std::string run = prepareRunDir(p.romDir, need);
        runDir_ = run;
        std::string dst = joinPath(run, drv + ".zip");
        removeTree(dst);
        linkOrCopy(over.empty() ? zip : over, dst);
        loadPath = dst;
        fpDat = &dat;
    } else if (!dat.empty()) {
        if (startsWith(dat, "//@merge") && over.empty())
            return "ROM " + set + " của bạn khác phiên bản với chủ phòng nên không chạy được.\nHãy tải lại " + set + ".zip.";
        if (startsWith(dat, "//@core:mame")) return "Phòng này chạy bằng lõi MAME (bản PC chưa có lõi MAME).";
        if (startsWith(dat, "//@core:")) {   // phòng lõi khác của app Android (PS1, PS2, Dreamcast / Naomi…)
            std::string id = trim(dat.substr(8)); id = id.substr(0, id.find_first_of(" \r\n"));
            std::string name = id == "pcsx_rearmed" ? "PS1" : id == "armsx2" ? "PS2" : id == "flycast" ? "Dreamcast / Naomi" : id;
            return "Phòng này chạy game " + name + " bằng lõi của app điện thoại — bản PC chỉ có lõi FBNeo (arcade) nên không vào được.";
        }
        std::string rdDrv;
        for (auto& l : split(dat, '\n')) { std::string t = trim(l); if (startsWith(lower(t), "drvname:")) rdDrv = trim(t.substr(8)); }
        auto need = runZips(db_, rdDrv.empty() ? set : rdDrv);
        need.push_back(set);
        std::string run = prepareRunDir(p.romDir, need);
        runDir_ = run;
        // bản hack chỉ chứa vài file: gộp với zip game gốc (//@base:<zip>) — file của bản hack đè file cùng tên
        std::string base;
        for (auto& l : split(dat, '\n')) if (startsWith(l, "//@base:")) base = trim(l.substr(8));
        if (!base.empty()) {
            std::string bz = joinPath(p.romDir, base + ".zip");
            if (!fileExists(bz)) return "Bản hack " + set + " cần thêm " + base + ".zip trong thư mục game.";
            std::string cacheDir = joinPath(p.system, "merge");
            makeDirs(cacheDir);
            std::string merged = joinPath(cacheDir, set + ".zip");
            std::string stamp = std::to_string(fileSize(zip)) + "_" + std::to_string(fileMtime(zip)) + "_" + std::to_string(fileSize(bz)) + "_" + std::to_string(fileMtime(bz));
            if (readFile(merged + ".stamp") != stamp || !fileExists(merged)) {
                std::vector<std::pair<std::string, std::string>> a, b, out;
                if (!zipReadAll(bz, a) || !zipReadAll(zip, b)) return "Không đọc được " + base + ".zip / " + set + ".zip để gộp";
                std::set<std::string> mine;
                for (auto& e : b) mine.insert(lower(e.first));
                for (auto& e : a) if (!mine.count(lower(e.first))) out.push_back(std::move(e));
                for (auto& e : b) out.push_back(std::move(e));
                if (!zipWriteStored(merged, out)) return "Không gộp được " + set + ".zip với " + base + ".zip";
                writeFile(merged + ".stamp", stamp);
            }
            std::string dst = joinPath(run, set + ".zip");
            removeTree(dst);
            linkOrCopy(merged, dst);
        }
        if (!over.empty() && base.empty()) {   // zip đã ghép file chương trình thay cho zip của bạn
            std::string dst = joinPath(run, set + ".zip");
            removeTree(dst);
            linkOrCopy(over, dst);
        }
        loadPath = joinPath(run, set + ".dat");
        writeFile(loadPath, dat);
        fpDat = &dat;
    }
    fingerprint_ = romFingerprint(zip, fpDat);
    std::string overrides = online ? "fbneo-hiscores=disabled\n" : "";
    auto& e = Engine::get();
    if (!fileExists(p.core)) return "Thiếu lõi giả lập: " + p.core;
    std::string err = e.load(p.core, p.system, p.saves, loadPath, overrides);
#ifdef FBA_IOS
    writeFile(joinPath(p.saves, set + ".zip.load.log"), e.logText() + "\n" + err);
#else
    writeFile(joinPath(exeDir(), "fbapc_log.txt"), e.logText());   // nhật ký nạp game (gửi khi cần sửa lỗi)
#endif
    if (!err.empty()) return err;
    loaded_ = true;
    buildButtons();
    e.setPaused(paused);   // online: chờ lệnh bắt đầu (GO) mới chạy
    e.start();
    if (!ipsSel.empty()) {   // bật các tuỳ chọn IPS rồi khởi động lại => lõi nạp driver kèm bản vá
        bool any = false;
        for (auto& o : parseOptions(e.optionsToString())) if (startsWith(o.key, "fbneo-ips-")) { e.setOption(o.key, "enabled"); any = true; }
        if (any) e.reset();
        else notice = "Lõi không nhận bản vá IPS đã chọn (kiểm tra file .dat)";
    }
    return "";
}

std::string Game::loadPak(const Paths& p, const std::string& pak, const std::string& overrides) {
    if (p.openborCore.empty() || !fileExists(p.openborCore))
        return "Bản cài này chưa có lõi OpenBOR (AnyBOR) nên chưa chơi được game .pak.";
    if (!fileExists(pak)) return "Không tìm thấy file " + pak;
    set_ = stemOf(pak);
    fingerprint_.clear();
    auto& e = Engine::get();
    std::string err = e.load(p.openborCore, p.system, p.saves, pak, overrides);   // tuỳ chọn OpenBOR đã lưu của game (anybor_engine…)
    writeFile(joinPath(p.saves, "openbor_log.txt"), e.logText());   // nhật ký nạp game (gửi khi cần sửa lỗi)
#ifdef FBA_IOS
    writeFile(joinPath(p.saves, set_ + ".pak.load.log"), e.logText() + "\n" + err);
#endif
    if (!err.empty()) return err;
    loaded_ = true;
    pak_ = true;
    // OpenBOR: Y = đánh, B = nhảy, A = chiêu đặc biệt, X = đòn phụ (giống Systems.consoleButtons bên Android)
    fireIds_ = {RP_Y, RP_B, RP_A, RP_X};
    fireNames_ = {"Đánh", "Nhảy", "Chiêu", "Đòn 2"};
    players_ = 1;
    e.setPaused(false);
    e.start();
    return "";
}

std::string Game::loadConsole(const Paths& p, int sys, const std::string& romPath, const std::string& set, const std::string& extraOpts) {
    const std::string& core = sys == 1 ? p.nesCore : sys == 2 ? p.snesCore : p.ps1Core;
    const char* name = sys == 1 ? "NES (fceumm)" : sys == 2 ? "SNES (snes9x)" : "PS1 (PCSX ReARMed)";
    if (core.empty() || !fileExists(core))
        return std::string("Bản cài này chưa có lõi ") + name + ". Hãy cập nhật bản .ipa mới.";
    if (!fileExists(romPath)) return "Không tìm thấy file " + romPath;
    set_ = set;
    fingerprint_.clear();
    auto& e = Engine::get();
    // giống Android chơi một mình: NES bật nút bắn liên tục (TB / TA) + ép xung CPU, SNES ép xung CPU để bớt khựng
    // PS1: mặc định lõi (BIOS thật nếu có scph*.bin trong system/, không thì BIOS giả lập)
    std::string ov = sys == 1 ? "fceumm_turbo_enable=Both\nfceumm_overclocking=2x-Postrender\n"
                   : sys == 2 ? "snes9x_overclock_cycles=compatible\n" : "";
    ov += extraOpts;   // tuỳ chọn người chơi đã lưu (PS1) — dòng sau ghi đè dòng trước
    std::string err = e.load(core, p.system, p.saves, romPath, ov);
    writeFile(joinPath(p.saves, set_ + (sys == 1 ? ".nes.load.log" : sys == 2 ? ".snes.load.log" : ".ps1.load.log")), e.logText() + "\n" + err);
    if (!err.empty()) return err;
    loaded_ = true;
    pak_ = false;
    sys_ = sys;
    if (sys == 1) {   // NES: B A + bắn liên tục (lõi fceumm: Y = TB, X = TA) — như Systems.consoleButtons Android
        fireIds_ = {RP_B, RP_A, RP_Y, RP_X};
        fireNames_ = {"B", "A", "TB", "TA"};
    } else if (sys == 2) {   // SNES: 2 hàng  Y X L / B A R
        fireIds_ = {RP_Y, RP_X, RP_L, RP_B, RP_A, RP_R};
        fireNames_ = {"Y", "X", "L", "B", "A", "R"};
    } else {                 // PS1: △ ○ ✕ □ L1 R1 L2 R2 (RetroPad X A B Y L R L2 R2) — như Systems.consoleButtons Android
        fireIds_ = {RP_X, RP_A, RP_B, RP_Y, RP_L, RP_R, RP_L2, RP_R2};
        fireNames_ = {"Tam giác", "Tròn", "X", "Vuông", "L1", "R1", "L2", "R2"};
    }
    players_ = 1;
    e.setPaused(false);
    e.start();
    return "";
}

void Game::stop() {
    if (!loaded_) return;
    auto& e = Engine::get();
    if (netActive_) e.netStop();
    e.stop();
    if (!runDir_.empty()) { removeTree(runDir_); runDir_.clear(); }   // xoá thư mục chạy tạm
    loaded_ = false;
    pak_ = false;
    sys_ = 0;
    netActive_ = false;
    netSlot_ = -1;
    hostOpts_.clear();
    for (auto& n : netNames) n.clear();
}

void Game::buildButtons() {
    fireIds_.clear(); fireNames_.clear();
    std::set<int> ports;
    static const std::regex sys("service|diag|test|reset|tilt|dip|coin|start|select|volume", std::regex::icase);
    static const std::regex macro("^\\s*(p\\d\\s+)?buttons\\s|\\b3x\\b|macro|[a-z0-9]\\+[a-z0-9]", std::regex::icase);
    for (auto& line : split(Engine::get().inputDescriptors(), '\n')) {
        auto f = split(line, '\x1f');
        if (f.size() < 5) continue;
        int port = atoi(f[0].c_str()), device = atoi(f[1].c_str()), id = atoi(f[3].c_str());
        const std::string& name = f[4];
        if ((device & 0xff) == 1) ports.insert(port);
        if (port != 0 || (device & 0xff) != 1) continue;
        if ((id >= RP_UP && id <= RP_RIGHT) || id == RP_SELECT || id == RP_START) continue;
        if (id > RP_R3 || std::regex_search(name, sys) || std::regex_search(name, macro)) continue;
        bool dup = false;
        for (int x : fireIds_) dup |= x == id;
        if (dup || fireIds_.size() >= 6) continue;
        fireIds_.push_back(id);
        fireNames_.push_back(name);
    }
    if (fireIds_.empty()) { fireIds_ = {DEFAULT_FIRE[0], DEFAULT_FIRE[1], DEFAULT_FIRE[2], DEFAULT_FIRE[3]}; fireNames_ = {"Nút 1", "Nút 2", "Nút 3", "Nút 4"}; }
    // FBNeo chỉ gửi mô tả phím sau khung đầu tiên => lúc vừa nạp dùng số cổng tay cầm (trước đây rơi về 2: game 4 người chỉ vào được 2)
    const int cp = Engine::get().controllerPorts();
    players_ = !ports.empty() ? std::min<int>(4, (int)ports.size()) : cp > 0 ? std::min(4, cp) : 2;
}

uint32_t Game::toRetro(uint32_t l) const {
    uint32_t m = 0;
    if (l & (1u << B_UP)) m |= 1u << RP_UP;
    if (l & (1u << B_DOWN)) m |= 1u << RP_DOWN;
    if (l & (1u << B_LEFT)) m |= 1u << RP_LEFT;
    if (l & (1u << B_RIGHT)) m |= 1u << RP_RIGHT;
    if (l & (1u << B_COIN)) m |= 1u << RP_SELECT;
    if (l & (1u << B_START)) m |= 1u << RP_START;
    for (int i = 0; i < 6; ++i) if (l & (1u << (B_A + i))) m |= 1u << (i < (int)fireIds_.size() ? fireIds_[i] : DEFAULT_FIRE[i]);
    for (int i = 6; i < 8 && i < (int)fireIds_.size(); ++i) if (l & (1u << (B_A + i))) m |= 1u << fireIds_[i];   // PS1 L2 / R2 (B_G, B_H)
    return m;
}

void Game::setInput(uint32_t logical) { if (loaded_) Engine::get().setInput(0, toRetro(logical)); }

void Game::setInputs(const uint32_t logical[4]) {
    if (!loaded_) return;
    auto& e = Engine::get();
    if (netActive_) {   // online: mọi phím / tay cầm điều khiển người chơi của máy này
        e.setInput(0, toRetro(logical[0] | logical[1] | logical[2] | logical[3]));
        return;
    }
    for (int p = 0; p < 4; ++p) e.setInput(p, toRetro(logical[p]));
}

bool Game::netStart(int fd, const GoInfo& go) {
    if (!loaded_) return false;
    if (!Engine::get().netStart(fd, go.slot, go.active, go.delay, go.needState, go.udpPort, go.token)) return false;
    netActive_ = true;
    netSlot_ = go.slot;
    this->go = go;
    for (int c = 0; c < 4; ++c) pmap[c] = c;
    for (auto& n : netNames) n.clear();
    for (auto& a : netAvatars) a.clear();
    chatIn.clear(); netError.clear();
    Engine::get().setPaused(false);
    if (go.slot == 0) sendNetOptions();   // chủ phòng: cả phòng dùng cùng DIP / cheat ngay từ khung đầu
    return true;
}

void Game::sendNetOptions(bool reset, bool service) {
    if (!netActive_ || netSlot_ != 0) return;
    std::string s;
    for (auto& o : parseOptions(Engine::get().optionsToString())) {
        if (!startsWith(o.key, "fbneo-dipswitch-") && !startsWith(o.key, "fbneo-cheat-")) continue;
        std::string v = o.current;
        for (auto& h : hostOpts_) if (h.first == o.key) v = h.second;
        s += o.key + "=" + v + "\n";
    }
    if (reset) s += "@reset=1\n";
    if (service) s += "@service=1\n";
    s += "@pmap=";
    for (int c = 0; c < 4; ++c) s += (char)('0' + pmap[c]);
    s += "\n";
    Engine::get().netOptions(s);
}

int Game::slotTarget(int ch) const {
    if (ch < 0 || ch > 3) return -1;
    int gp = std::max(1, std::min(4, players_));
    for (int k = 1; k < gp; ++k) {
        int q = chOfPl((pmap[ch] + k) % gp);
        if (q >= 0 && q < 4 && q != ch && netNames[q].empty()) return q;
    }
    return -1;
}

std::string Game::requestSlotSwitch() {
    if (!netActive_) return "Chưa vào trận";
    if (netSlot_ < 0) return "Bạn đang xem, bấm \"Vào chơi\" trước";
    if (slotTarget(netSlot_) < 0) return "Không còn vị trí PL trống để đổi";
    // cả chủ phòng cũng xin qua máy chủ: máy chủ kiểm tra mọi người đều dùng app mới
    Engine::get().netSend(22, {});
    if (netSlot_ != 0) notice = "Đang đổi vị trí…";
    return "";
}

void Game::hostSwitchSlot(int ch) {
    if (!netActive_ || netSlot_ != 0) return;
    int q = slotTarget(ch);
    if (q < 0) return;
    int old[4]; for (int c = 0; c < 4; ++c) old[c] = pmap[c];
    std::swap(pmap[q], pmap[ch]);
    sendNetOptions();
    onPmapChanged(old);
}

void Game::onPmapChanged(const int* old) {
    for (int c = 0; c < 4; ++c) {
        if (old[c] == pmap[c]) continue;
        if (c == netSlot_) notice = "Bạn giờ điều khiển PL" + std::to_string(pmap[c] + 1);
        else if (!netNames[c].empty()) notice = netNames[c] + " chuyển sang PL" + std::to_string(pmap[c] + 1);
    }
}

void Game::setGameOption(const std::string& key, const std::string& value) {
    if (netActive_ && netSlot_ == 0) {
        bool found = false;
        for (auto& h : hostOpts_) if (h.first == key) { h.second = value; found = true; }
        if (!found) hostOpts_.push_back({key, value});
        sendNetOptions();
    } else Engine::get().setOption(key, value);
}

void Game::netSend(int type, const std::vector<uint8_t>& p) { if (netActive_) Engine::get().netSend(type, p); }

void Game::stopNet() {
    if (netActive_) Engine::get().netStop();
    netActive_ = false;
    netSlot_ = -1;
}

void Game::pollNet() {
    if (!netActive_) return;
    std::vector<uint8_t> b;
    int guard = 0;
    while (guard++ < 50 && Engine::get().netPoll(b)) {
        if (b.empty()) continue;
        Reader r(b);
        switch (b[0]) {
            case Proto::ROOM: {
                std::string code = r.str(); r.str(); r.str(); r.u8(); r.u8();
                std::string names[4];
                for (auto& n : names) n = r.str();
                r.u16(); r.u8();
                if (r.more(8)) for (auto& p : netPings) { int v = r.u16(); p = v == 0xffff ? -1 : v; }
                if (r.more()) { for (auto& a : netAvatars) a = r.str(); r.u8(); }
                netSpecs.clear();
                if (r.more(2)) { int n = r.u16(); for (int i = 0; i < n; ++i) netSpecs.push_back(r.str()); }
                netCode = code;
                for (int i = 0; i < 4; ++i) {
                    if (!names[i].empty() && names[i] != netNames[i])
                        notice = "➜ " + names[i] + " đã vào PL" + std::to_string(plOf(i) + 1) + (i == netSlot_ ? "" : " (bỏ xu là chơi)");
                    else if (names[i].empty() && !netNames[i].empty())
                        notice = "✖ " + netNames[i] + " (PL" + std::to_string(plOf(i) + 1) + ") đã rời phòng";
                    netNames[i] = names[i];
                }
                break;
            }
            case 17:   // M_OPTS từ chủ phòng
                if (b.size() > 5) {
                    std::string t((const char*)b.data() + 5, b.size() - 5);
                    if (t.find("@service=1") != std::string::npos) notice = "Chủ phòng mở menu cài đặt máy (F2)";
                    else if (t.find("@reset=1") != std::string::npos) notice = "Chủ phòng cho cả phòng chơi lại từ đầu";
                    size_t k = t.find("@pmap=");
                    if (netSlot_ != 0 && k != std::string::npos && k + 10 <= t.size()) {
                        int np[4], seen = 0;
                        for (int c = 0; c < 4; ++c) { np[c] = t[k + 6 + c] - '0'; if (np[c] >= 0 && np[c] < 4) seen |= 1 << np[c]; }
                        if (seen == 15 && memcmp(np, pmap, sizeof np) != 0) {
                            int old[4]; memcpy(old, pmap, sizeof old); memcpy(pmap, np, sizeof np);
                            onPmapChanged(old);
                        }
                    }
                }
                break;
            case 22:   // người chơi xin đổi vị trí (máy chủ ghi slot người xin)
                if (netSlot_ == 0 && b.size() >= 2) hostSwitchSlot(b[1]);
                break;
            case Proto::NOTICE: notice = r.str(); break;
            case Proto::CHATMSG: chatIn.push_back(parseChat(r)); break;
            case Proto::USERS: usersIn = parseUsers(r); usersArrived = true; break;
            case Proto::AVATAR_DATA: {
                std::string id = r.str();
                uint32_t n = r.u32();
                std::string d;
                if (n > 0 && r.p + n <= r.n) d.assign((const char*)r.b + r.p, n);
                avatarsIn.push_back({id, d});
                break;
            }
            case Proto::ERROR: netError = r.str(); break;
            default: break;
        }
    }
}

}  // namespace fba
