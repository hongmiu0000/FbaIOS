// ---------------------------------------------------------------- trong trận: bảng phòng, chat, voice, mời, xem lại, xuất video, auto click
// (được #include vào main.cpp)

struct ChatLog { std::string text; double at; uint32_t col; };
static std::vector<ChatLog> g_chatLog;
static bool g_chatInput = false, g_roomPanel = false, g_inviteWait = false, g_inviteList = false;
static double g_inviteAt = 0;
static char g_roomChat[300] = "";
static bool g_micMouse = false;

static void addChatLine(const std::string& t, uint32_t col = ui::WHITE) {
    g_chatLog.push_back({t, now(), col});
    if (g_chatLog.size() > 60) g_chatLog.erase(g_chatLog.begin());
}

// ---- auto click
static int turboHalf() { return 1 + (int)std::lround((100 - std::max(0, std::min(100, A.turboSpeed))) * 14 / 100.0); }
static uint32_t fireMaskAll() { uint32_t m = 0; for (int i = 0; i < 6; ++i) m |= 1u << (B_A + i); return m; }
static void applyTurbo() {
    if (!A.game.loaded()) return;
    uint32_t logical = A.turboMode == 1 ? (A.turboOn ? fireMaskAll() : 0) : A.turboMode == 2 ? A.turboButtons : 0;
    uint32_t m = A.game.toRetro(logical);
    for (int p = 0; p < 4; ++p) Engine::get().setTurbo(p, m, turboHalf());
}
static void saveTurbo() {
    A.cfg.set("turboMode", std::to_string(A.turboMode)); A.cfg.set("turboSpeed", std::to_string(A.turboSpeed));
    A.cfg.set("turboButtons", std::to_string(A.turboButtons)); A.cfg.set("turboOn", A.turboOn ? "1" : "0");
    A.cfg.save();
    applyTurbo();
}

static void uiTurboPanel() {
    ui::textCol(ui::SUB, "Kiểu auto click");
    const char* modes[] = {"Tắt", "Công tắc (phím bật / tắt)", "Chọn nút"};
    for (int i = 0; i < 3; ++i) {
        if (i) ImGui::SameLine(0, 8);
        ImGui::PushID(i);
        if (ui::chip(modes[i], A.turboMode == i)) { A.turboMode = i; saveTurbo(); }
        ImGui::PopID();
    }
    ui::subText("• Công tắc: bấm phím auto click (mặc định %s) để bật / tắt, bật lên thì mọi nút bấm đều tự bấm liên tục.\n"
                "• Chọn nút: chỉ những nút được chọn luôn tự bấm liên tục khi giữ.",
                A.turboKey > 0 ? SDL_GetScancodeName((SDL_Scancode)A.turboKey) : "chưa gán");
    if (A.turboMode == 2) {
        ui::textCol(ui::SUB, "Nút được auto click");
        int fc = std::max(1, std::min(6, A.game.loaded() ? A.game.fireCount() : 6));
        static const char* L[6] = {"A", "B", "C", "D", "E", "F"};
        for (int f = 0; f < fc; ++f) {
            if (f) ImGui::SameLine(0, 6);
            uint32_t bit = 1u << (B_A + f);
            ImGui::PushID(100 + f);
            if (ui::chip(L[f], A.turboButtons & bit, ImVec2(46, 34))) { A.turboButtons ^= bit; saveTurbo(); }
            ImGui::PopID();
        }
    }
    if (A.turboMode == 1) {
        if (ui::chip(A.turboOn ? "AUTO đang BẬT" : "AUTO đang tắt", A.turboOn, ImVec2(200, 36))) { A.turboOn = !A.turboOn; saveTurbo(); }
    }
    double ps = 60.0 / (2 * turboHalf());
    ui::textCol(ui::TEXT, "Tốc độ: %d  (≈ %.1f lần/giây)", A.turboSpeed, ps);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::SliderInt("##ts", &A.turboSpeed, 0, 100, "")) saveTurbo();
    ui::subText("100 = nhanh nhất game nhận được (30 lần/giây). Một số game cần chậm hơn mới ăn phím.");
}

// ---- voice
static void startVoice() {
    A.voice.stop();
    if (!A.voiceOn) return;
    std::string srv = A.lobby.server().empty() ? std::string(A.server) : A.lobby.server();
    std::string host = srv; int tcp = 7777;
    size_t c = srv.rfind(':');
    if (c != std::string::npos) { host = srv.substr(0, c); tcp = atoi(srv.c_str() + c + 1); }
    A.voice.volume = A.voiceVolume / 100.f;
    A.voice.start(host, A.game.go.udpPort, A.game.go.token, tcp);
    addChatLine(std::string("Muốn nói chuyện: nhấn giữ phím ") + (A.voiceKey > 0 ? SDL_GetScancodeName((SDL_Scancode)A.voiceKey) : "micro") +
                " (hoặc giữ nút micro góc dưới phải) rồi nói.", ui::YELLOW);
}

static std::string voiceName(int who) {
    if (who < 4) return A.game.netNames[who].empty() ? "PL" + std::to_string(who + 1) : A.game.netNames[who];
    size_t i = (size_t)(who - 4);
    return i < A.game.netSpecs.size() ? A.game.netSpecs[i] : "người xem";
}

static void setTalk(bool on) {
    if (!A.voice.running()) return;
    if (on && !A.voice.talking()) { if (!A.voice.startTalk()) addChatLine("Micro: " + A.voice.takeError(), ui::WARN); }
    else if (!on && A.voice.talking()) A.voice.stopTalk();
}

// ---- xem lại trận
static Mp4Writer g_mp4;
static std::thread g_exportTh;
static std::atomic<bool> g_exporting{false}, g_exportStop{false};
static std::atomic<int> g_exportPos{0}, g_exportTotal{0};
static std::string g_exportPath, g_exportErr;
static std::atomic<bool> g_exportDone{false};

static std::string videosDir() {
#ifdef _WIN32
    PWSTR p = nullptr;
    std::string d;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &p)) && p) {
        int n = WideCharToMultiByte(CP_UTF8, 0, p, -1, nullptr, 0, nullptr, nullptr);
        d.assign(n - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, p, -1, &d[0], n, nullptr, nullptr);
    }
    if (p) CoTaskMemFree(p);
    if (d.empty()) d = joinPath(A.base, "videos");
    return joinPath(d, "FBA Online");
#else
    return joinPath(A.base, "videos");
#endif
}

static void startExport() {
    FrameInfo fi = Engine::get().frameInfo();
    float aspect = fi.aspect > 0.1f ? fi.aspect : 4.f / 3.f;
    if (fi.rotation & 1) aspect = 1.f / aspect;
    int H = 720, W = ((int)std::lround(H * aspect) + 1) & ~1;
    std::string dir = videosDir();
    makeDirs(dir);
    time_t t = time(nullptr);
    char stamp[32];
    strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", localtime(&t));
    g_exportPath = joinPath(dir, A.game.set() + "_" + stamp + ".mp4");
    std::string err;
    Engine::get().setPaused(true);
    if (!g_mp4.open(g_exportPath, W, H, fi.fps, (int)fi.sampleRate, err)) { A.modalMsg = "Không xuất video được.\n" + err; return; }
    g_exporting = true; g_exportStop = false; g_exportDone = false; g_exportErr.clear();
    if (g_exportTh.joinable()) g_exportTh.join();
    g_exportTh = std::thread([W, H] {
        std::vector<uint8_t> yuv((size_t)W * H * 3 / 2);
        std::vector<int16_t> au(16384 * 2);
        while (!g_exportStop.load()) {
            int n = Engine::get().replayExportFrame(yuv.data(), W, H, au.data(), 16384);
            if (n < 0) break;
            if (!g_mp4.frame(yuv.data(), au.data(), n)) { g_exportErr = "Lỗi khi ghi video"; break; }
            auto st = split(Engine::get().replayStatus(), ':');
            if (st.size() >= 2) { g_exportPos = atoi(st[0].c_str()); g_exportTotal = atoi(st[1].c_str()); }
        }
        if (!g_mp4.close() && g_exportErr.empty()) g_exportErr = "Không hoàn tất được file video";
        g_exporting = false;
        g_exportDone = true;
    });
}

static void playReplay(const std::string& path, bool exportVideo) {
    ReplayData d;
    std::string err;
    if (!replayParse(readFile(path), d, err)) { A.modalMsg = "Không xem được trận này.\n" + err; return; }
    std::string dat, ini;
    splitCheats(d.dat, dat, ini);
    auto miss = missingZips(A.db, A.paths.romDir, d.game);
    for (auto& line : split(dat, '\n'))
        if (startsWith(line, "//@base:")) { std::string b = trim(line.substr(8)); if (!fileExists(joinPath(A.paths.romDir, b + ".zip"))) miss.push_back(b); }
    if (!miss.empty()) { fetchThen(miss, false, [path, exportVideo] { playReplay(path, exportVideo); }); return; }
    err = prepareHostDat(d.game, dat);
    if (err.empty()) err = A.game.load(A.paths, d.game, dat, ini, true, true);
    if (!err.empty()) { A.modalMsg = "Không xem được trận này.\n" + err; return; }
    std::vector<uint32_t> pads = d.pads;
    auto opts = d.opts;
    if (!Engine::get().replayStart(d.state, d.startFrame, std::move(pads), std::move(opts))) {
        A.game.stop();
        A.modalMsg = "Không xem được trận này: bản ROM hoặc lõi giả lập khác lúc ghi trận.";
        return;
    }
    A.replayOn = true;
    A.repPlayers = d.players;
    A.repSpeed = 1;
    A.repPaused = false;
    enterGame();
    Engine::get().replaySpeed(1);
    if (exportVideo) startExport();
    else Engine::get().setPaused(false);
}

static void stopReplay() {
    if (g_exporting.load()) { g_exportStop = true; if (g_exportTh.joinable()) g_exportTh.join(); }
    Engine::get().replayStop();
    A.replayOn = false;
    A.repPlayers.clear();
}

/** Thanh điều khiển xem lại (dưới màn hình). */
static void uiReplayBar(int W, int H) {
    if (!A.replayOn) return;
    auto st = split(Engine::get().replayStatus(), ':');
    int pos = st.size() >= 2 ? atoi(st[0].c_str()) : 0, total = st.size() >= 2 ? atoi(st[1].c_str()) : 0;
    bool done = st.size() >= 3 && st[2] == "1";
    float bw = std::min(760.f, W - 40.f);
    ImGui::SetNextWindowPos(ImVec2(W * .5f, H - 14.f), 0, ImVec2(.5f, 1));
    fitWindowSize(ImVec2(bw, 0));
    ImGui::SetNextWindowBgAlpha(0.94f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 22);
    ImGui::Begin("replaybar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav);
    if (g_exporting.load() || g_exportDone.load()) {
        int p = g_exportPos.load(), t = std::max(1, g_exportTotal.load());
        ui::textCol(ui::HEAD, "Đang xuất video… %s / %s", replayClock(p / 60).c_str(), replayClock(t / 60).c_str());
        ImGui::ProgressBar((float)p / t, ImVec2(bw - 190, 28));
        ImGui::SameLine();
        if (ui::soft("Huỷ", ImVec2(150, 34))) { g_exportStop = true; }
    } else {
        if (ui::orange(A.repPaused || done ? "▶" : "❚❚", ImVec2(56, 38))) {
            if (done) { leaveGame(); ImGui::End(); ImGui::PopStyleVar(); return; }
            A.repPaused = !A.repPaused; Engine::get().setPaused(A.repPaused);
        }
        ImGui::SameLine(0, 8);
        std::string sp = std::to_string(A.repSpeed) + "x";
        if (ui::blue(sp.c_str(), ImVec2(60, 38))) { A.repSpeed = A.repSpeed == 1 ? 2 : A.repSpeed == 2 ? 4 : 1; Engine::get().replaySpeed(A.repSpeed); }
        ImGui::SameLine(0, 12);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 5);
        ImGui::ProgressBar(total ? (float)pos / total : 0.f, ImVec2(bw - 330, 28), (replayClock(pos / 60) + " / " + replayClock(total / 60)).c_str());
        ImGui::SameLine(0, 12);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 5);
        if (ui::soft(done ? "Xong · Thoát" : "Thoát", ImVec2(150, 38))) { leaveGame(); ImGui::End(); ImGui::PopStyleVar(); return; }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    if (g_exportDone.exchange(false)) {
        if (g_exportTh.joinable()) g_exportTh.join();
        std::string err = g_exportErr, path = g_exportPath;
        leaveGame();
        if (!err.empty() && !g_exportStop.load()) A.modalMsg = "Xuất video lỗi: " + err;
        else if (!g_exportStop.load()) {
            A.modalMsg = "Đã xuất video:\n" + path;
#ifdef _WIN32
            std::wstring arg = L"/select,\"" + plat_widen(path) + L"\"";
            ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
#endif
        }
    }
}

// ---- thanh tên kéo được + bảng phòng
static void nameBar(int W, float top) {
    std::vector<std::pair<std::string, std::string>> ppl;   // tên, ảnh
    std::vector<int> slots;
    if (A.replayOn) { for (auto& p : A.repPlayers) { ppl.push_back({p.name, p.avatar}); slots.push_back(p.slot); } }
    else for (int pl = 0; pl < 4; ++pl) { int i = A.game.chOfPl(pl); if (!A.game.netNames[i].empty()) { ppl.push_back({A.game.netNames[i], A.game.netAvatars[i]}); slots.push_back(i); } }
    if (ppl.empty()) return;
    float x = (float)atof(A.cfg.get("namebar_x", "-1").c_str()), y = (float)atof(A.cfg.get("namebar_y", "-1").c_str());
    if (x < 0 || y < 0 || x > W - 40) ImGui::SetNextWindowPos(ImVec2(W * .5f, top + 8), ImGuiCond_Appearing, ImVec2(.5f, 0));
    else ImGui::SetNextWindowPos(ImVec2(x, std::max(y, top)), ImGuiCond_Appearing);
    ImGui::SetNextWindowBgAlpha(0.9f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 24);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 6));
    ImGui::Begin("names", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    for (size_t i = 0; i < ppl.size(); ++i) {
        if (i) { ImGui::SameLine(0, 10); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 6); ui::textCol(0xE8833A, "VS"); ImGui::SameLine(0, 10); }
        float y0 = ImGui::GetCursorPosY();
        ui::avatar(ppl[i].second, ppl[i].first, 30);
        ImGui::SameLine(0, 6);
        ImGui::SetCursorPosY(y0 + 5);
        bool me = !A.replayOn && slots[i] == A.game.netSlot();
        ui::textCol(me ? ui::HEAD : ui::TEXT, "%s", ppl[i].first.c_str());
    }
    if (ImGui::IsWindowHovered() && ImGui::IsMouseReleased(0)) {
        ImVec2 p = ImGui::GetWindowPos();
        A.cfg.set("namebar_x", std::to_string((int)p.x)); A.cfg.set("namebar_y", std::to_string((int)p.y)); A.cfg.save();
    }
    if (ImGui::IsWindowHovered()) ImGui::SetTooltip("Kéo để di chuyển");
    ImGui::End();
    ImGui::PopStyleVar(2);
}

static void requestInviteList() {
    g_inviteWait = true; g_inviteAt = now();
    A.game.usersArrived = false;
    A.game.netSend(Proto::USERS_REQ, {});
}

static void uiRoomPanel(int W, int H, float top) {
    bool online = A.game.netActive();
    if (!online) return;
    // nút mở bảng (góc trên trái)
    ImGui::SetNextWindowPos(ImVec2(10, top + 10));
    ImGui::SetNextWindowBgAlpha(0.9f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
    ImGui::Begin("roomtab", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav);
    std::string t = "PHÒNG " + A.game.netCode + (g_roomPanel ? "  ‹" : "  ›");
    if (ui::pill(t.c_str(), ui::HEAD, ui::WHITE, ImVec2(0, 34), 0, ui::icon("ui/g_people.png"))) g_roomPanel = !g_roomPanel;
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Bảng phòng (Tab)");
    ImGui::End();
    ImGui::PopStyleVar(2);
    // khi chờ danh sách mời
    if (g_inviteWait) {
        if (A.game.usersArrived) { g_inviteWait = false; g_inviteList = true; }
        else if (now() - g_inviteAt > 4) { g_inviteWait = false; toast("Máy chủ chưa trả lời danh sách người chơi"); }
    }
    if (!g_roomPanel) return;
    ImGui::SetNextWindowPos(ImVec2(10, top + 56));
    fitWindowSize(ImVec2(300, 0));
    ImGui::SetNextWindowBgAlpha(0.96f);
    ImGui::Begin("roompanel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav);
    float cw = ImGui::GetContentRegionAvail().x;
    ui::textCol(ui::SUB, "NGƯỜI CHƠI");
    std::set<int> spk;
    for (int s : A.voice.speaking()) spk.insert(s);
    for (int plI = 0; plI < 4; ++plI) {
        int i = A.game.chOfPl(plI);   // hàng theo PL, dữ liệu theo kênh mạng
        ImGui::PushID(plI);
        const std::string& n = A.game.netNames[i];
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        static const uint32_t pc[4] = {0x2B8FB3, 0xE8684A, 0xE0A020, 0x22A88F};
        dl->AddRectFilled(p, ImVec2(p.x + 40, p.y + 24), ui::col(pc[plI]), 8);
        std::string pl = "PL" + std::to_string(plI + 1);
        dl->AddText(ImVec2(p.x + 8, p.y + 2), IM_COL32_WHITE, pl.c_str());
        ImGui::Dummy(ImVec2(40, 24));
        ImGui::SameLine(0, 6);
        bool mutedP;
        { std::lock_guard<std::mutex> lk(A.voice.mutedMu); mutedP = A.voice.muted.count(i) > 0; }
        std::string label = (mutedP ? "[tắt tiếng] " : "") + (n.empty() ? std::string("— trống —") : n) + (i == A.game.netSlot() ? " (bạn)" : "") + (spk.count(i) ? "  ♪" : "");
        if (ImGui::Selectable(label.c_str(), false, 0, ImVec2(cw - 46 - 60, 24)) && !n.empty() && i != A.game.netSlot()) {
            std::lock_guard<std::mutex> lk(A.voice.mutedMu);
            if (!A.voice.muted.erase(i)) A.voice.muted.insert(i);
        }
        int pg = A.game.netPings[i];
        if (!n.empty() && pg >= 0) { ImGui::SameLine(cw - 50); ui::textCol(pg < 80 ? ui::OK : pg < 160 ? 0xE0A020 : ui::WARN, "%d ms", pg); }
        ImGui::PopID();
    }
    ui::textCol(ui::SUB, "ĐANG XEM (%d)", (int)A.game.netSpecs.size());
    if (A.game.netSpecs.empty()) ui::subText("Chưa có ai xem");
    for (size_t i = 0; i < A.game.netSpecs.size(); ++i) ui::textCol(ui::TEXT, "• %s%s", A.game.netSpecs[i].c_str(), spk.count(4 + (int)i) ? "  ♪" : "");
    if (A.voice.running()) {
        ui::subText("Voice: %s. Bấm tên một người để tắt / bật tiếng voice của họ.",
                    A.voice.udpOk() ? "đường UDP nhanh" : A.voice.tcpOk() ? "đường TCP dự phòng" : "đang kết nối…");
        bool all = A.voice.muteAll.load();
        if (ui::chip(all ? "Đã tắt tiếng mọi người" : "Tắt tiếng mọi người", all, ImVec2(cw, 34))) A.voice.muteAll = !all;
    }
    ImGui::Dummy(ImVec2(0, 4));
    if (A.game.netSlot() >= 0 && A.game.playerCount() > 1) {
        std::string sw = "Đổi vị trí (đang PL" + std::to_string(A.game.plOf(A.game.netSlot()) + 1) + ")";
        if (ui::orange(sw.c_str(), ImVec2(cw, 38))) { std::string e = A.game.requestSlotSwitch(); if (!e.empty()) toast(e); }
    }
    if (ui::blue("Mời người chơi", ImVec2(cw, 38))) requestInviteList();
    if (ui::soft("Chat (Enter)", ImVec2(cw, 38))) g_chatInput = true;
    if (A.game.netSlot() < 0 && ui::orange("Vào chơi", ImVec2(cw, 38))) {
        std::string code = A.game.netCode;
        leaveGame();
        startJoin(code, false);
        ImGui::End();
        return;
    }
    if (ui::danger("Rời phòng", ImVec2(cw, 38))) { leaveGame(); ImGui::End(); return; }
    ImGui::End();

    if (g_inviteList) { ImGui::OpenPopup("Mời vào phòng"); g_inviteList = false; }
    fitWindowSize(ImVec2(400, 460));
    if (ImGui::BeginPopupModal("Mời vào phòng", nullptr, ImGuiWindowFlags_NoResize)) {
        std::set<std::string> inRoom;
        for (auto& n : A.game.netNames) if (!n.empty()) inRoom.insert(n);
        std::string myName = A.lobby.me().name;
        int shown = 0;
        ImGui::BeginChild("il", ImVec2(0, -48));
        for (auto& u : A.game.usersIn) {
            if (u.status != 0 || u.name == myName || inRoom.count(u.name)) continue;
            ++shown;
            ImGui::PushID(u.uid.c_str());
            ui::avatar(u.avatar, u.name, 36);
            ImGui::SameLine(0, 8);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 7);
            ImGui::TextUnformatted(u.name.c_str());
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 80);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 4);
            if (ui::orange("Mời", ImVec2(80, 32))) { Writer w; w.str(u.uid); A.game.netSend(Proto::INVITE, w.b); }
            ImGui::PopID();
        }
        if (!shown) ui::subText("Không có ai đang ở sảnh chờ để mời.");
        ImGui::EndChild();
        if (ui::soft("Đóng", ImVec2(-1, 40))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

/** Chat nổi (góc dưới trái, mờ dần sau 10 giây) + ô nhập khi bấm Enter. */
static void uiGameChat(int W, int H) {
    bool online = A.game.netActive();
    double t = now();
    std::vector<const ChatLog*> show;
    for (auto& c : g_chatLog) if (g_chatInput || t - c.at < 10) show.push_back(&c);
    if (show.size() > 8) show.erase(show.begin(), show.end() - 8);
    if (!show.empty() || g_chatInput) {
        ImGui::SetNextWindowPos(ImVec2(12, H - (A.replayOn ? 86.f : 14.f)), 0, ImVec2(0, 1));
        fitWindowSize(ImVec2(std::min(520.f, W * 0.5f), 0));
        ImGui::SetNextWindowBgAlpha(g_chatInput ? 0.85f : 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, g_chatInput ? 1.f : 0.f);
        ImGui::Begin("gchat", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav |
                                           (g_chatInput ? 0 : ImGuiWindowFlags_NoInputs));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (auto* c : show) {
            float a = g_chatInput ? 1.f : (float)std::min(1.0, (10 - (t - c->at)) / 2.0);
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImVec2 ts = ImGui::CalcTextSize(c->text.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x - 16);
            dl->AddRectFilled(ImVec2(p.x - 6, p.y - 2), ImVec2(p.x + ts.x + 8, p.y + ts.y + 2), IM_COL32(20, 30, 40, (int)(150 * a)), 8);
            ImGui::PushStyleColor(ImGuiCol_Text, ui::vcol(c->col, a));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 16);
            ImGui::TextUnformatted(c->text.c_str());
            ImGui::PopTextWrapPos();
            ImGui::PopStyleColor();
        }
        if (g_chatInput) {
            if (!online) { g_chatInput = false; }
            else {
                ImGui::SetKeyboardFocusHere();
                bool send = ui::input("##rc", "Nhập tin nhắn rồi Enter (Esc để đóng)", g_roomChat, sizeof g_roomChat, -1, ImGuiInputTextFlags_EnterReturnsTrue);
                if (send) {
                    if (trim(g_roomChat).size()) { Writer w; w.u8(Proto::CH_ROOM).str("").str(trim(g_roomChat)); A.game.netSend(Proto::CHAT, w.b); }
                    g_roomChat[0] = 0;
                    g_chatInput = false;
                }
                if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { g_chatInput = false; g_roomChat[0] = 0; }
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }
    // micro + người đang nói
    if (A.voice.running()) {
        std::vector<std::string> parts;
        if (A.voice.talking()) {
            int lv = A.voice.micLevel();
            int bars = lv < 150 ? 0 : lv < 600 ? 1 : lv < 2000 ? 2 : lv < 6000 ? 3 : lv < 14000 ? 4 : 5;
            std::string b;
            for (int i = 0; i < 5; ++i) b += i < bars ? "▮" : "▯";
            parts.push_back("Bạn đang nói " + b);
        }
        auto spk = A.voice.speaking();
        if (!spk.empty()) {
            std::string s = "♪ ";
            for (size_t i = 0; i < spk.size(); ++i) { if (i) s += ", "; s += voiceName(spk[i]); }
            parts.push_back(s);
        }
        std::string e = A.voice.takeError();
        if (!e.empty()) addChatLine("Micro: " + e, ui::WARN);
        if (!parts.empty()) {
            std::string all;
            for (size_t i = 0; i < parts.size(); ++i) { if (i) all += "   ·   "; all += parts[i]; }
            ImGui::SetNextWindowPos(ImVec2(W * .5f, g_menuH + 60), 0, ImVec2(.5f, 0));
            ImGui::SetNextWindowBgAlpha(0.85f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::vcol(0x14785A, 0.85f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 14);
            ImGui::Begin("speak", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav);
            ui::textCol(ui::WHITE, "%s", all.c_str());
            ImGui::End();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
        }
        // nút micro tròn (nhấn giữ chuột để nói)
#ifdef FBA_IOS
        ImGui::SetNextWindowPos(ImVec2(W * .5f, H - (A.replayOn ? 90.f : 14.f)), 0, ImVec2(.5f, 1));   // giữa dưới: góc phải là nút bắn
#else
        ImGui::SetNextWindowPos(ImVec2(W - 20.f, H - (A.replayOn ? 90.f : 20.f)), 0, ImVec2(1, 1));
#endif
        ImGui::SetNextWindowBgAlpha(0);
        ImGui::Begin("mic", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBackground);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##mic", ImVec2(64, 64));
        bool held = ImGui::IsItemActive();
        if (held != g_micMouse) { g_micMouse = held; setTalk(held); }
        bool on = A.voice.talking();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 c(p.x + 32, p.y + 32);
        dl->AddCircleFilled(c, on ? 31 : 28, on ? IM_COL32(229, 72, 77, 235) : IM_COL32(30, 30, 36, 160), 40);
        dl->AddCircle(c, on ? 31 : 28, on ? IM_COL32_WHITE : ui::col(ui::ACCENT, 210), 40, 2.5f);
        // vẽ micro
        dl->AddRectFilled(ImVec2(c.x - 7, c.y - 17), ImVec2(c.x + 7, c.y + 4), IM_COL32_WHITE, 7);
        dl->PathArcTo(ImVec2(c.x, c.y - 2), 12, 0.15f, 3.0f, 16);
        dl->PathStroke(IM_COL32_WHITE, 0, 2.5f);
        dl->AddLine(ImVec2(c.x, c.y + 10), ImVec2(c.x, c.y + 16), IM_COL32_WHITE, 2.5f);
        dl->AddLine(ImVec2(c.x - 7, c.y + 16), ImVec2(c.x + 7, c.y + 16), IM_COL32_WHITE, 2.5f);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Nhấn giữ để nói (hoặc giữ phím %s)", A.voiceKey > 0 ? SDL_GetScancodeName((SDL_Scancode)A.voiceKey) : "micro");
        ImGui::End();
    }
}

/** Mỗi khung khi đang chơi online: lấy chat / ảnh / lỗi từ kết nối phòng. */
static void tickGameNet() {
    if (!A.game.netActive()) return;
    for (auto& m : A.game.chatIn) addChatLine((m.ch == Proto::CH_PRIVATE ? "[Riêng] " : "") + m.fromName + ": " + m.text);
    A.game.chatIn.clear();
    for (auto& a : A.game.avatarsIn) ui::avatarFeed(a.first, a.second);
    A.game.avatarsIn.clear();
    if (!A.game.netError.empty()) {
        std::string e = A.game.netError;
        A.game.netError.clear();
        leaveGame();
        A.modalMsg = e;
    }
}

static void resetGameUi() {
    g_chatLog.clear();
    g_chatInput = false; g_roomPanel = false; g_inviteWait = false; g_inviteList = false; g_micMouse = false;
    g_roomChat[0] = 0;
    g_showTurbo = false;
}

// ---------------------------------------------------------------- hệ thống: cập nhật bản PC, BIOS, bản vá
static std::mutex g_updMu;
static std::string g_updVer, g_updZip, g_cfgServer;
static std::vector<std::string> g_updNotes;
static std::atomic<bool> g_updReady{false};
static bool g_updShown = false;

static int cmpVersion(const std::string& a, const std::string& b) {
    auto pa = split(a, '.'), pb = split(b, '.');
    for (size_t i = 0; i < std::max(pa.size(), pb.size()); ++i) {
        int x = i < pa.size() ? atoi(pa[i].c_str()) : 0, y = i < pb.size() ? atoi(pb[i].c_str()) : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

static void checkUpdate() {
    std::thread([] {
        const char* cfg = getenv("FBA_CONFIG_URL") ? getenv("FBA_CONFIG_URL") : CONFIG_URL;
        std::string body, err;
        if (!httpGet(std::string(cfg) + (strchr(cfg, '?') ? "&" : "?") + "t=" + std::to_string((long long)time(nullptr)), body, err)) return;
        Json j = Json::parse(body);
        if (j.type != Json::OBJ) return;
        std::lock_guard<std::mutex> lk(g_updMu);
#ifdef FBA_IOS
        // iOS: ô Sheet iosVersion / iosIpa / iosNotes (app không tự cài được: mở link tải file .ipa để ký lại bằng Sideloadly)
        g_updVer = j["iosVersion"].str();
        g_updZip = j["iosIpa"].str();
#else
        g_updVer = j["pcVersion"].str();
        g_updZip = j["pcZip"].str();
#endif
        g_cfgServer = trim(j["server"].str());
        g_updNotes.clear();
#ifdef FBA_IOS
        auto& n = j["iosNotes"];
#else
        auto& n = j["pcNotes"];
#endif
        for (size_t i = 0; i < n.size(); ++i) g_updNotes.push_back(n[i].str());
        g_updReady = true;
    }).detach();
}

/** BIOS Neo Geo / PGM: thiếu (hoặc neogeo.zip bản cũ thiếu sp-s3.sp1) => hỏi tải tự động. */
static std::vector<std::string> missingBios(bool& oldNeo) {
    std::vector<std::string> out;
    oldNeo = false;
#ifdef FBA_IOS
    ensureRootZip("neogeo.zip"); ensureRootZip("pgm.zip");   // BIOS đặt trong thư mục con: liên kết tạm ra thư mục gốc
#endif
    std::string neo = joinPath(A.paths.romDir, "neogeo.zip");
    if (!fileExists(neo)) out.push_back("neogeo");
    else {
        std::vector<ZipEntry> es;
        bool has = false;
        if (zipList(neo, es)) for (auto& e : es) if (endsWithI(e.name, "sp-s3.sp1")) has = true;
        if (!has) { out.push_back("neogeo"); oldNeo = true; }
    }
    if (!fileExists(joinPath(A.paths.romDir, "pgm.zip"))) out.push_back("pgm");
    return out;
}

static void uiSystemDialogs() {
    // cập nhật bản PC + máy chủ online từ bảng cấu hình
    if (g_updReady.exchange(false)) {
        std::lock_guard<std::mutex> lk(g_updMu);
        if (!g_cfgServer.empty() && A.cfg.get("server_custom") != "1" && g_cfgServer != A.server) {
            strncpy(A.server, g_cfgServer.c_str(), sizeof A.server - 1);
            A.cfg.set("server", A.server); A.cfg.save();
        }
        if (!g_updVer.empty() && !g_updZip.empty() && cmpVersion(g_updVer, APP_VERSION) > 0 && A.cfg.get("skip_version") != g_updVer) g_updShown = true;
    }
    bool anyPopup = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    if (g_updShown && A.screen != App::PLAYING && !anyPopup) { ImGui::OpenPopup("Có bản PC mới"); g_updShown = false; anyPopup = true; }
#ifdef FBA_IOS
    fitWindowSize(ImVec2(480, 0));
    if (ImGui::BeginPopupModal("Có bản PC mới", nullptr, ImGuiWindowFlags_NoResize)) {
        std::lock_guard<std::mutex> lk(g_updMu);
        float cw = ImGui::GetContentRegionAvail().x, bw = (cw - 10) / 2;
        ImGui::PushFont(ui::fontBig()); ui::textCol(ui::HEAD, "iFba Online %s", g_updVer.c_str()); ImGui::PopFont();
        ui::subText("Bản đang dùng: %s", APP_VERSION);
        for (auto& n : g_updNotes) { ImGui::PushTextWrapPos(); ImGui::TextWrapped("•  %s", n.c_str()); ImGui::PopTextWrapPos(); }
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::PushTextWrapPos(); ui::subText("Tải file .ipa mới rồi cài đè bằng Sideloadly (cùng Apple ID). ROM, save, cài đặt giữ nguyên."); ImGui::PopTextWrapPos();
        if (ui::orange("Tải bản mới", ImVec2(bw, 42))) { iosOpenUrl(g_updZip); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ui::soft("Để sau", ImVec2(bw, 42))) { A.cfg.set("skip_version", g_updVer); A.cfg.save(); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
    if (false)
#endif
    {
    fitWindowSize(ImVec2(480, 0));
    if (ImGui::BeginPopupModal("Có bản PC mới", nullptr, ImGuiWindowFlags_NoResize)) {
        std::lock_guard<std::mutex> lk(g_updMu);
        auto& us = SelfUpdate::state();
        int ph = us.phase.load();
        float cw = ImGui::GetContentRegionAvail().x, bw = (cw - 10) / 2;
        ImGui::PushFont(ui::fontBig()); ui::textCol(ui::HEAD, "FBA Online PC %s", g_updVer.c_str()); ImGui::PopFont();
        ui::subText("Bản đang dùng: %s", APP_VERSION);
        for (auto& n : g_updNotes) { ImGui::PushTextWrapPos(); ImGui::TextWrapped("•  %s", n.c_str()); ImGui::PopTextWrapPos(); }
        ImGui::Dummy(ImVec2(0, 4));
        if (ph == SelfUpdate::DOWNLOADING || ph == SelfUpdate::INSTALLING) {
            uint64_t g = us.got, t = us.total;
            float fr = t ? (float)g / (float)t : 0.f;
            char ov[64];
            if (ph == SelfUpdate::INSTALLING) snprintf(ov, sizeof ov, "Đang cài đặt…");
            else if (t) snprintf(ov, sizeof ov, "Đang tải %.1f / %.1f MB", g / 1048576.0, t / 1048576.0);
            else snprintf(ov, sizeof ov, "Đang tải %.1f MB", g / 1048576.0);
            ImGui::ProgressBar(ph == SelfUpdate::INSTALLING ? 1.f : fr, ImVec2(cw, 26), ov);
            ImGui::Dummy(ImVec2(0, 4));
            if (ph == SelfUpdate::DOWNLOADING && ui::soft("Huỷ", ImVec2(cw, 40))) us.cancel = true;
        } else if (ph == SelfUpdate::READY) {
            // cài xong: tự mở lại app sau 1,5 giây
            static double readyAt = 0;
            if (readyAt == 0) readyAt = now();
            ui::textCol(ui::OK, "Đã cài xong bản %s. App đang mở lại…", g_updVer.c_str());
            if (now() - readyAt > 1.5 || ui::orange("Mở lại ngay", ImVec2(cw, 42))) {
                if (SelfUpdate::relaunch(A.base)) g_quit = true;
                else { readyAt = now() + 1e9; toast("Không tự mở lại được, hãy mở lại FBA Online PC"); g_quit = true; }
            }
        } else {
            if (ph == SelfUpdate::FAILED) {
                std::string e;
                { std::lock_guard<std::mutex> lk2(us.mu); e = us.err; }
                ImGui::PushTextWrapPos(); ui::textCol(ui::WARN, "Cập nhật không thành công: %s", e.c_str()); ImGui::PopTextWrapPos();
                ImGui::Dummy(ImVec2(0, 2));
            } else ui::subText("App sẽ tự tải bản mới, cài đè lên bản cũ rồi mở lại. Cài đặt, ROM, save giữ nguyên.");
            if (ui::orange(ph == SelfUpdate::FAILED ? "Thử lại" : "Cập nhật ngay", ImVec2(bw, 42))) SelfUpdate::start(A.base, g_updZip, g_updVer, g_updNotes);
            ImGui::SameLine();
            if (ui::soft("Để sau", ImVec2(bw, 42))) { A.cfg.set("skip_version", g_updVer); A.cfg.save(); ImGui::CloseCurrentPopup(); }
            if (ph == SelfUpdate::FAILED) {
                if (ImGui::Button("Tải thủ công bằng trình duyệt…")) {
#ifdef _WIN32
                    ShellExecuteW(nullptr, L"open", plat_widen(g_updZip).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#endif
                }
            }
        }
        ImGui::EndPopup();
    }
    }   // hết khối bản PC (iOS: bỏ qua)
    // vừa tự cập nhật xong (lần mở đầu tiên của bản mới)
    static bool doneChecked = false;
    static std::string doneVer;
    static std::vector<std::string> doneNotes;
    if (!doneChecked) {
        doneChecked = true;
        if (SelfUpdate::finishPending(A.base, doneVer, doneNotes)) { ImGui::OpenPopup("Đã cập nhật"); anyPopup = true; }
    }
    fitWindowSize(ImVec2(460, 0));
    if (ImGui::BeginPopupModal("Đã cập nhật", nullptr, ImGuiWindowFlags_NoResize)) {
        float cw = ImGui::GetContentRegionAvail().x;
        ImGui::PushFont(ui::fontBig()); ui::textCol(ui::OK, "Đã cập nhật lên %s", doneVer.c_str()); ImGui::PopFont();
        for (auto& n : doneNotes) { ImGui::PushTextWrapPos(); ImGui::TextWrapped("•  %s", n.c_str()); ImGui::PopTextWrapPos(); }
        ImGui::Dummy(ImVec2(0, 4));
        if (ui::orange("Đã hiểu", ImVec2(cw, 42))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    // BIOS (một lần mỗi lần mở app)
    static bool biosAsked = false;
    if (!biosAsked && A.screen == App::LIBRARY && !A.roms.empty() && !A.fetch.running() && !anyPopup) {
        biosAsked = true;
        bool old;
        if (!missingBios(old).empty()) ImGui::OpenPopup("Cần tải BIOS");
    }
    fitWindowSize(ImVec2(480, 0));
    if (ImGui::BeginPopupModal("Cần tải BIOS", nullptr, ImGuiWindowFlags_NoResize)) {
        bool old;
        auto miss = missingBios(old);
        float cw = ImGui::GetContentRegionAvail().x;
        ImGui::PushTextWrapPos();
        ImGui::TextWrapped("Game Neo Geo (KOF, Metal Slug…) và PGM (Tam Quốc Chí…) cần các file BIOS sau:");
        for (auto& b : miss)
            ui::textCol(ui::HEAD, "•  %s", b == "neogeo" ? (old ? "Bios Neogeo (neogeo.zip) — bản đang có đã cũ, thiếu sp-s3.sp1" : "Bios Neogeo (neogeo.zip)") : "Bios Pgm (pgm.zip)");
        ImGui::PopTextWrapPos();
        ui::subText("Bấm \"Tải tự động\": app tự tải từ thư mục ROM trên Drive về thư mục game.");
        if (ui::orange("Tải tự động", ImVec2((cw - 10) / 2, 42))) {
            ImGui::CloseCurrentPopup();
            fetchThen(miss, old, [] { toast("Đã tải đủ BIOS"); });
        }
        ImGui::SameLine();
        if (ui::soft("Để sau", ImVec2((cw - 10) / 2, 42)) || miss.empty()) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    // bản vá đã được áp dụng
    static double lastCheck = 0;
    static Patches::Notice notice;
    static bool showNotice = false;
    if (A.screen != App::PLAYING && !showNotice && now() - lastCheck > 3 && !A.patches.running() && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) {
        lastCheck = now();
        if (A.patches.pendingNotice(A.db, notice)) { showNotice = true; A.patches.fetchNotes(); ImGui::OpenPopup("Bản vá đã được áp dụng"); }
    }
    fitWindowSize(ImVec2(560, 0));
    if (ImGui::BeginPopupModal("Bản vá đã được áp dụng", nullptr, ImGuiWindowFlags_NoResize)) {
        // nội dung trang "BanVa" trên Sheet (gõ gì hiện nấy)
        float cw = ImGui::GetContentRegionAvail().x;
        patchNotesBody(nullptr);
        if (ui::orange("Đã hiểu", ImVec2(cw, 42))) { A.patches.clearNotice(); showNotice = false; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}
