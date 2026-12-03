// ---------------------------------------------------------------- sảnh: người online, bạn bè, chat, tin riêng, hồ sơ, quản trị, mời
// (được #include vào main.cpp — dùng chung trạng thái A và các hàm ở đó)

static std::string g_pmUid, g_pmName, g_pmAv;
static bool g_pmOpen = false;
static uint32_t g_pmSerial = 0;
static std::vector<Invite> g_invites;
static bool g_profileOpen = false, g_adminOpen = false, g_nameDlg = false, g_passDlg = false;
static std::string g_adminUid, g_adminName;
static bool g_adminUserOpen = false;
// tạo phòng
static bool g_createDlg = false;
static RomEntry g_createRom;
static char g_roomTitle[96] = "", g_roomPass[32] = "";
static int g_roomDelay = 3;
static std::string g_inviteUid, g_inviteName;   // tạo phòng xong thì mời người này

static void openPm(const std::string& uid, const std::string& name, const std::string& av) {
    g_pmUid = uid; g_pmName = name; g_pmAv = av; g_pmOpen = true; g_pmSerial = 0;
    A.lobby.setOpenPm(uid);
    A.lobby.history(uid);
}

/** Một dòng chat: ảnh tròn + tên đậm màu HEAD + nội dung. */
static void chatRow(const ChatMsg& m, float w) {
    ImGui::PushID(&m);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::avatarDraw(ImGui::GetWindowDrawList(), p, 30, m.fromAvatar, m.fromName, false);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 40, p.y));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - 50);
    ui::textCol(ui::HEAD, "%s", m.fromName.c_str());
    ImGui::TextWrapped("%s", m.text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    float h = std::max(ImGui::GetItemRectSize().y, 30.f);
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h + 8));
    ImGui::Dummy(ImVec2(0, 0));
    ImGui::PopID();
}

/** Ô nhập + nút Gửi. Trả về true khi gửi (buf có nội dung). */
static bool chatInput(const char* id, char* buf, size_t n) {
    bool send = ui::input(id, "Nhập tin nhắn…", buf, n, ImGui::GetContentRegionAvail().x - 86, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    bool click = ui::orange("Gửi", ImVec2(76, 40));
    if ((send || click) && trim(buf).size()) {
        if (send) ImGui::SetKeyboardFocusHere(-1);
        return true;
    }
    return false;
}

static void chatPanel(float h) {
    ui::beginCard("chatcard", ImVec2(0, h), ui::BG, ui::LINE, 14);
    ui::cardTitle(ui::icon("ui/tab_chat.png"), "Chat sảnh");
    ImGui::BeginChild("chatlog", ImVec2(0, -50));
    auto msgs = A.lobby.chat();
    float w = ImGui::GetContentRegionAvail().x;
    if (msgs.empty()) ui::subText("Chưa có tin nhắn. Chào mọi người đi!");
    for (auto& m : msgs) chatRow(m, w);
    static uint32_t seen = 0;
    if (A.lobby.chatSerial() != seen) { seen = A.lobby.chatSerial(); ImGui::SetScrollHereY(1.0f); }
    ImGui::EndChild();
    if (chatInput("##chat", A.chatBuf, sizeof A.chatBuf)) { A.lobby.sendChat(trim(A.chatBuf)); A.chatBuf[0] = 0; }
    ui::endCard();
}

/** Chấm đỏ số tin chưa đọc ở góc ảnh. */
static void redBadge(ImDrawList* dl, ImVec2 at, int n) {
    if (n <= 0) return;
    std::string t = n > 99 ? "99+" : std::to_string(n);
    ImGui::PushFont(ui::fontSmall());
    ImVec2 ts = ImGui::CalcTextSize(t.c_str());
    float w = std::max(ts.x + 10, ts.y + 4), h = ts.y + 4;
    ImVec2 a(at.x - w * .5f, at.y - h * .5f);
    dl->AddRectFilled(a, ImVec2(a.x + w, a.y + h), ui::col(0xE5484D), h * .5f);
    dl->AddRect(a, ImVec2(a.x + w, a.y + h), IM_COL32_WHITE, h * .5f, 0, 1.5f);
    dl->AddText(ImVec2(a.x + (w - ts.x) * .5f, a.y + 2), IM_COL32_WHITE, t.c_str());
    ImGui::PopFont();
}

static void inviteToNewRoom(const std::string& uid, const std::string& name) {
    g_inviteUid = uid; g_inviteName = name;
    g_onlineTab = 0; g_creating = true;
    toast("Chọn game để tạo phòng và mời " + name);
}

static const RoomItem* findRoom(const std::string& code, std::vector<RoomItem>& rooms) {
    for (auto& r : rooms) if (r.code == code) return &r;
    return nullptr;
}

/** Thẻ một người: ảnh + tên + trạng thái + các nút. */
static void personCard(const std::string& uid, const std::string& name, const std::string& av, const std::string& sub, uint32_t subCol,
                       bool off, const std::function<void(float)>& buttons, float btnW, const std::string& avName = "") {
    ImGui::PushID(uid.c_str());
    ui::beginCard("p", ImVec2(-6, 0), off ? 0xFAFCFD : ui::BG, ui::LINE, 12);
    ImVec2 c0 = ImGui::GetCursorPos();
    ImVec2 sp = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (off) dl->PushClipRectFullScreen();
    ui::avatarDraw(dl, sp, 44, av, avName.empty() ? name : avName);
    redBadge(dl, ImVec2(sp.x + 40, sp.y + 4), A.lobby.unread(uid));
    if (off) { dl->AddCircleFilled(ImVec2(sp.x + 22, sp.y + 22), 22, IM_COL32(255, 255, 255, 110)); dl->PopClipRect(); }
    ImGui::SetCursorPos(ImVec2(c0.x + 56, c0.y + 1));
    ImGui::BeginGroup();
    ui::textCol(off ? ui::SUB : ui::TEXT, "%s", name.c_str());
    ImGui::PushFont(ui::fontSmall()); ui::textCol(subCol, "%s", sub.c_str()); ImGui::PopFont();
    ImGui::EndGroup();
    float cw = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPos(ImVec2(c0.x + cw - btnW, c0.y + 4));
    buttons(c0.y + 4);
    ImGui::SetCursorPos(ImVec2(c0.x, c0.y + 46));
    ImGui::Dummy(ImVec2(0, 0));
    ui::endCard();
    ImGui::PopID();
}

static void uiUsersTab() {
    auto users = A.lobby.users();
    auto rooms = A.lobby.rooms();
    Me me = A.lobby.me();
    int nOn = 0;
    for (auto& u : users) if (u.status != 3) ++nOn;
    ImGui::BeginChild("users", ImVec2(0, 0));
    ui::textCol(ui::OK, "● ĐANG ONLINE (%d)", nOn);
    bool offHeader = false;
    for (auto& u : users) {
        bool off = u.status == 3;
        if (off && !offHeader) { offHeader = true; ImGui::Dummy(ImVec2(0, 4)); ui::textCol(ui::SUB, "○ OFFLINE (%d)", (int)users.size() - nOn); }
        std::string name = (u.admin ? "♛ " : "") + u.name + (u.guest ? " (khách)" : "") + (u.uid == me.uid ? " (bạn)" : "") + (u.muted && me.admin ? "  [bị chặn chat]" : "");
        bool mine = u.uid == me.uid;
        float bw = mine ? 0 : 92 + 8 + 110 + (u.status != 0 && !off ? 8 + 70 : 0) + (!off && u.status == 0 ? 8 + 80 : 0) + (me.admin && !u.admin ? 8 + 44 : 0);
        personCard(u.uid, name, u.avatar, Proto::statusText(u.status, u.room), u.status == 0 ? ui::OK : ui::SUB, off, [&](float y) {
            if (mine) return;
            if (!off && u.status == 0) { if (ui::orange("Mời", ImVec2(80, 36))) inviteToNewRoom(u.uid, u.name); ImGui::SameLine(0, 8); }
            if (!off && u.status != 0 && !u.room.empty()) {
                if (ui::blue("Xem", ImVec2(70, 36))) { if (findRoom(u.room, rooms)) startJoin(u.room, true); else toast("Phòng không còn"); }
                ImGui::SameLine(0, 8);
            }
            if (ui::soft("Nhắn tin", ImVec2(92, 36))) openPm(u.uid, u.name, u.avatar);
            ImGui::SameLine(0, 8);
            if (u.isFriend) ui::pill("bạn bè", ui::SURFACE2, ui::OK, ImVec2(110, 36));
            else if (!u.guest && !me.guest) { if (ui::pill("+ Kết bạn", ui::ACCENT, ui::ON_ACCENT, ImVec2(110, 36))) { A.lobby.friendAdd(u.uid); toast("Đã gửi lời mời kết bạn tới " + u.name); } }
            else ImGui::Dummy(ImVec2(110, 36));
            if (me.admin && !u.admin) {
                ImGui::SameLine(0, 8);
                if (ui::soft("⋮", ImVec2(44, 36))) { g_adminUid = u.uid; g_adminName = u.name; g_adminUserOpen = true; }
            }
        }, bw, u.name);
    }
    if (users.empty()) ui::subText("Đang lấy danh sách người chơi…");
    ImGui::EndChild();
}

static void uiFriendsTab() {
    Me me = A.lobby.me();
    ImGui::BeginChild("friends", ImVec2(0, 0));
    if (me.guest) { ui::subText("Tài khoản khách không có danh sách bạn bè."); ImGui::EndChild(); return; }
    auto reqs = A.lobby.requests();
    auto fr = A.lobby.friends();
    auto rooms = A.lobby.rooms();
    if (!reqs.empty()) {
        ui::textCol(ui::HEAD, "Lời mời kết bạn (%d)", (int)reqs.size());
        for (auto& q : reqs)
            personCard(q.uid, q.name, q.avatar, "muốn kết bạn với bạn", ui::HEAD, false, [&](float) {
                if (ui::orange("Đồng ý", ImVec2(100, 36))) A.lobby.friendAdd(q.uid);
                ImGui::SameLine(0, 8);
                if (ui::soft("Từ chối", ImVec2(100, 36))) A.lobby.friendRemove(q.uid);
            }, 208);
        ImGui::Dummy(ImVec2(0, 6));
    }
    ui::textCol(ui::HEAD, "Bạn bè (%d)", (int)fr.size());
    if (fr.empty()) ui::subText("Chưa có bạn. Vào tab Đang online, bấm \"+ Kết bạn\" cạnh người muốn kết bạn.");
    static std::string confirmDel;
    for (auto& f : fr) {
        std::string sub = f.online ? Proto::statusText(f.status, f.room) : "offline";
        float bw = 92 + 8 + 70 + (f.online && f.status != 0 ? 78 : 0) + (f.online && f.status == 0 ? 88 : 0);
        personCard(f.uid, std::string(f.online ? "● " : "○ ") + f.name, f.avatar, sub, f.online && f.status == 0 ? ui::OK : ui::SUB, !f.online, [&](float) {
            if (f.online && f.status != 0 && !f.room.empty()) {
                if (ui::blue("Xem", ImVec2(70, 36))) { if (findRoom(f.room, rooms)) startJoin(f.room, true); else toast("Phòng không còn"); }
                ImGui::SameLine(0, 8);
            }
            if (f.online && f.status == 0) { if (ui::orange("Mời", ImVec2(80, 36))) inviteToNewRoom(f.uid, f.name); ImGui::SameLine(0, 8); }
            if (ui::soft("Nhắn tin", ImVec2(92, 36))) openPm(f.uid, f.name, f.avatar);
            ImGui::SameLine(0, 8);
            bool sure = confirmDel == f.uid;
            if (ui::danger(sure ? "Chắc?" : "Xoá", ImVec2(70, 36))) { if (sure) { A.lobby.friendRemove(f.uid); confirmDel.clear(); } else confirmDel = f.uid; }
        }, bw, f.name);
    }
    ImGui::EndChild();
}

/** Cửa sổ tin nhắn riêng (nổi, kéo được). */
static void uiPmWindow() {
    if (!g_pmOpen) return;
    ImGui::SetNextWindowSize(ImVec2(440, 520), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(.5f, .5f));
    std::string title = "Tin nhắn · " + g_pmName + "###pm";
    bool open = true;
    if (ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoCollapse)) {
        ui::avatar(g_pmAv, g_pmName, 40);
        ImGui::SameLine(0, 10);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 9);
        ui::textCol(ui::HEAD, "%s", g_pmName.c_str());
        ImGui::BeginChild("pmlog", ImVec2(0, -50), ImGuiChildFlags_Borders);
        auto msgs = A.lobby.pm(g_pmUid);
        float w = ImGui::GetContentRegionAvail().x;
        if (msgs.empty()) ui::subText("Bắt đầu trò chuyện với %s (gửi được cả khi bạn ấy offline).", g_pmName.c_str());
        for (auto& m : msgs) chatRow(m, w);
        if (A.lobby.chatSerial() != g_pmSerial) { g_pmSerial = A.lobby.chatSerial(); ImGui::SetScrollHereY(1.0f); }
        ImGui::EndChild();
        static char buf[300] = "";
        if (chatInput("##pmin", buf, sizeof buf)) { A.lobby.chat(Proto::CH_PRIVATE, g_pmUid, trim(buf)); buf[0] = 0; }
    }
    ImGui::End();
    if (!open) { g_pmOpen = false; A.lobby.setOpenPm(""); }
}

/** Bảng chọn ảnh từ máy (Windows). "" = huỷ. */
static std::string pickImageFile() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH] = L"";
    OPENFILENAMEW of{};
    of.lStructSize = sizeof of;
    of.lpstrFilter = L"Ảnh (PNG, JPEG, BMP)\0*.png;*.jpg;*.jpeg;*.bmp\0Tất cả\0*.*\0";
    of.lpstrFile = buf; of.nMaxFile = MAX_PATH;
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    of.lpstrTitle = L"Chọn ảnh đại diện";
    if (!GetOpenFileNameW(&of)) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, buf, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, &s[0], n, nullptr, nullptr);
    return s;
#else
    const char* e = getenv("FBA_AVATAR_FILE");   // thử nghiệm trên Linux
    return e ? e : "";
#endif
}

static void changeAvatar() {
    std::string f = pickImageFile();
    if (f.empty()) return;
    std::string err;
    std::string jpg = ui::avatarJpegFromFile(f, err);
    if (jpg.empty()) { A.modalMsg = err; return; }
    A.lobby.setAvatar(jpg);
    toast("Đang đổi ảnh đại diện…");
}

static void uiProfile() {
    Me me = A.lobby.me();
    if (g_profileOpen) { ImGui::OpenPopup("Tài khoản"); g_profileOpen = false; }
    ImGui::SetNextWindowSize(ImVec2(420, 0));
    if (ImGui::BeginPopupModal("Tài khoản", nullptr, ImGuiWindowFlags_NoResize)) {
        float cw = ImGui::GetContentRegionAvail().x;
        ImGui::SetCursorPosX((cw - 84) * .5f + ImGui::GetStyle().WindowPadding.x);
        ui::avatar(me.avatar, me.name, 84);
        ImGui::PushFont(ui::fontBig());
        ImGui::SetCursorPosX((cw - ImGui::CalcTextSize(me.name.c_str()).x) * .5f + ImGui::GetStyle().WindowPadding.x);
        ui::textCol(ui::TEXT, "%s", me.name.c_str());
        ImGui::PopFont();
        std::string sub = me.admin ? "♛ QUẢN TRỊ · @" + me.login : "@" + me.login;
        ImGui::SetCursorPosX((cw - ImGui::CalcTextSize(sub.c_str()).x) * .5f + ImGui::GetStyle().WindowPadding.x);
        ui::textCol(ui::SUB, "%s", sub.c_str());
        ImGui::Dummy(ImVec2(0, 4));
        auto item = [&](const char* ic, const char* t, uint32_t bg = ui::BG, uint32_t fg = ui::TEXT) {
            return ui::pill(t, bg, fg, ImVec2(cw, 44), ui::LINE, ui::icon(ic));
        };
        if (!me.guest) {
            if (item("ui/p_avatar.png", "Đổi ảnh đại diện")) { ImGui::CloseCurrentPopup(); changeAvatar(); }
            if (item("ui/p_name.png", "Đổi tên hiển thị")) {
                if (!me.canRename && !me.admin) toast("Tên hiển thị chỉ đặt một lần. Liên hệ quản trị viên để được đổi tên.");
                else { ImGui::CloseCurrentPopup(); g_nameDlg = true; }
            }
            if (item("ui/p_pass.png", "Đổi mật khẩu")) { ImGui::CloseCurrentPopup(); g_passDlg = true; }
        }
        if (me.admin && item("ui/p_admin.png", "Quản trị người chơi")) { ImGui::CloseCurrentPopup(); g_adminOpen = true; A.lobby.admin(Proto::ADM_LIST); }
        if (item("ui/p_logout.png", "Đăng xuất", 0xFDE3DC, ui::WARN)) {
            ImGui::CloseCurrentPopup();
            A.lobby.close(); A.cfg.set("session", ""); A.cfg.save();
        }
        if (ui::soft("Đóng", ImVec2(cw, 40))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (g_nameDlg) { ImGui::OpenPopup("Đổi tên hiển thị"); g_nameDlg = false; }
    ImGui::SetNextWindowSize(ImVec2(400, 0));
    if (ImGui::BeginPopupModal("Đổi tên hiển thị", nullptr, ImGuiWindowFlags_NoResize)) {
        static char buf[48] = "";
        if (ImGui::IsWindowAppearing()) { strncpy(buf, me.name.c_str(), sizeof buf - 1); ImGui::SetKeyboardFocusHere(); }
        float cw = ImGui::GetContentRegionAvail().x;
        ui::subText("2–20 ký tự, không trùng người khác.");
        bool go = ui::input("##nm", "tên mới", buf, sizeof buf, cw, ImGuiInputTextFlags_EnterReturnsTrue);
        if ((ui::orange("Lưu", ImVec2((cw - 10) / 2, 40)) || go) && trim(buf).size()) { A.lobby.setName(trim(buf)); ImGui::CloseCurrentPopup(); }
        ImGui::SameLine();
        if (ui::soft("Huỷ", ImVec2((cw - 10) / 2, 40))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (g_passDlg) { ImGui::OpenPopup("Đổi mật khẩu"); g_passDlg = false; }
    ImGui::SetNextWindowSize(ImVec2(400, 0));
    if (ImGui::BeginPopupModal("Đổi mật khẩu", nullptr, ImGuiWindowFlags_NoResize)) {
        static char o[64] = "", n1[64] = "", n2[64] = "";
        float cw = ImGui::GetContentRegionAvail().x;
        ui::input("##o", "mật khẩu cũ", o, sizeof o, cw, ImGuiInputTextFlags_Password);
        ui::input("##n1", "mật khẩu mới (tối thiểu 6 ký tự)", n1, sizeof n1, cw, ImGuiInputTextFlags_Password);
        ui::input("##n2", "nhập lại mật khẩu mới", n2, sizeof n2, cw, ImGuiInputTextFlags_Password);
        if (ui::orange("Đổi", ImVec2((cw - 10) / 2, 40))) {
            if (strcmp(n1, n2) != 0) toast("Hai lần nhập mật khẩu mới không giống nhau");
            else if (strlen(n1) < 6) toast("Mật khẩu mới tối thiểu 6 ký tự");
            else { A.lobby.setPass(o, n1); o[0] = n1[0] = n2[0] = 0; ImGui::CloseCurrentPopup(); }
        }
        ImGui::SameLine();
        if (ui::soft("Huỷ", ImVec2((cw - 10) / 2, 40))) { o[0] = n1[0] = n2[0] = 0; ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

/** Các nút quản trị cho một người. */
static void adminActions(const std::string& uid, const std::string& name, bool muted, bool banned, float w) {
    auto b = [&](const char* ic, const char* t, uint32_t bg = ui::BG, uint32_t fg = ui::TEXT) { return ui::pill(t, bg, fg, ImVec2(w, 38), ui::LINE, ui::icon(ic)); };
    if (b("ui/a_mute.png", muted ? "Bỏ chặn chat" : "Chặn chat")) A.lobby.admin(muted ? Proto::ADM_UNMUTE : Proto::ADM_MUTE, uid);
    if (banned) { if (b("ui/a_ok.png", "Mở khoá tài khoản")) A.lobby.admin(Proto::ADM_UNBAN, uid); }
    else {
        ui::textCol(ui::SUB, "Khoá tài khoản:");
        float bw = (w - 16) / 3;
        if (ui::danger("1 ngày", ImVec2(bw, 34))) A.lobby.admin(Proto::ADM_BAN, uid, 24);
        ImGui::SameLine(0, 8);
        if (ui::danger("7 ngày", ImVec2(bw, 34))) A.lobby.admin(Proto::ADM_BAN, uid, 24 * 7);
        ImGui::SameLine(0, 8);
        if (ui::danger("Vĩnh viễn", ImVec2(bw, 34))) A.lobby.admin(Proto::ADM_BAN, uid, 0);
    }
    if (b("ui/p_name.png", "Cho phép đổi tên 1 lần")) A.lobby.admin(Proto::ADM_ALLOW_RENAME, uid);
    if (b("ui/a_kick.png", "Mời ra khỏi máy chủ")) A.lobby.admin(Proto::ADM_KICK, uid);
    static std::string sure;
    if (b("ui/a_delete.png", sure == uid ? "Bấm lần nữa để XOÁ tài khoản" : "Xoá tài khoản", 0xFDE3DC, ui::WARN)) {
        if (sure == uid) { A.lobby.admin(Proto::ADM_DELETE, uid); sure.clear(); } else sure = uid;
    }
    (void)name;
}

static void uiAdmin() {
    if (g_adminUserOpen) { ImGui::OpenPopup("Quản trị###adm1"); g_adminUserOpen = false; }
    ImGui::SetNextWindowSize(ImVec2(380, 0));
    if (ImGui::BeginPopupModal("Quản trị###adm1", nullptr, ImGuiWindowFlags_NoResize)) {
        ui::textCol(ui::HEAD, "%s", g_adminName.c_str());
        bool muted = false;
        for (auto& u : A.lobby.users()) if (u.uid == g_adminUid) muted = u.muted;
        float cw = ImGui::GetContentRegionAvail().x;
        adminActions(g_adminUid, g_adminName, muted, false, cw);
        if (ui::soft("Đóng", ImVec2(cw, 38))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (!g_adminOpen) return;
    ImGui::SetNextWindowSize(ImVec2(720, 560), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(.5f, .5f));
    if (ImGui::Begin("Quản trị người chơi", &g_adminOpen, ImGuiWindowFlags_NoCollapse)) {
        static char q[48] = "";
        ui::input("##aq", "Tìm tên / tài khoản", q, sizeof q, 300);
        ImGui::SameLine();
        if (ui::soft("Làm mới", ImVec2(110, 38))) A.lobby.admin(Proto::ADM_LIST);
        static std::string sel;
        auto list = A.lobby.adminList();
        ImGui::BeginChild("al", ImVec2(330, 0), ImGuiChildFlags_Borders);
        std::string ql = lower(q);
        for (auto& e : list) {
            if (!ql.empty() && lower(e.name).find(ql) == std::string::npos && lower(e.login).find(ql) == std::string::npos) continue;
            ImGui::PushID(e.uid.c_str());
            std::string label = e.name + "  @" + e.login + (e.banned ? "  [khoá]" : "") + (e.muted ? "  [chặn chat]" : "");
            ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##s", sel == e.uid, 0, ImVec2(0, 36))) sel = e.uid;
            ui::avatarDraw(ImGui::GetWindowDrawList(), ImVec2(p.x + 2, p.y + 2), 32, e.avatar, e.name, false);
            ImGui::GetWindowDrawList()->AddText(ImVec2(p.x + 42, p.y + 8), ui::col(e.banned ? ui::WARN : ui::TEXT), label.c_str());
            ImGui::PopID();
        }
        if (list.empty()) ui::subText("Đang tải danh sách…");
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("ad", ImVec2(0, 0));
        for (auto& e : list) if (e.uid == sel) {
            ui::avatar(e.avatar, e.name, 56);
            ImGui::SameLine(0, 10);
            ImGui::BeginGroup();
            ui::textCol(ui::TEXT, "%s", e.name.c_str());
            ui::textCol(ui::SUB, "@%s", e.login.c_str());
            if (e.banned) ui::textCol(ui::WARN, e.banUntil ? "Đang bị khoá có thời hạn" : "Đang bị khoá vĩnh viễn");
            ImGui::EndGroup();
            adminActions(e.uid, e.name, e.muted, e.banned, ImGui::GetContentRegionAvail().x);
        }
        if (sel.empty()) ui::subText("Chọn một người bên trái.");
        ImGui::EndChild();
    }
    ImGui::End();
}

/** Lời mời vào phòng (nhận ở sảnh). */
static void uiInvites() {
    for (auto& i : A.lobby.takeInvites()) g_invites.push_back(i);
    if (g_invites.empty()) return;
    if (!ImGui::IsPopupOpen("Lời mời chơi")) ImGui::OpenPopup("Lời mời chơi");
    ImGui::SetNextWindowSize(ImVec2(420, 0));
    if (ImGui::BeginPopupModal("Lời mời chơi", nullptr, ImGuiWindowFlags_NoResize)) {
        Invite in = g_invites.front();
        float cw = ImGui::GetContentRegionAvail().x;
        ui::avatar(in.fromAvatar, in.fromName, 56);
        ImGui::SameLine(0, 12);
        ImGui::BeginGroup();
        ui::textCol(ui::HEAD, "%s", in.fromName.c_str());
        ImGui::PushTextWrapPos(cw);
        ImGui::TextWrapped("mời bạn vào phòng %s chơi %s", in.code.c_str(), in.title.empty() ? in.game.c_str() : in.title.c_str());
        ImGui::PopTextWrapPos();
        ui::badge((in.game + ".zip").c_str(), ui::BLUE_BG, ui::BLUE_FG);
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, 6));
        bool have = fileExists(joinPath(A.paths.romDir, in.game + ".zip"));
        if (ui::orange(have ? "Vào chơi" : "Tải & vào chơi", ImVec2((cw - 10) / 2, 42))) {
            g_invites.erase(g_invites.begin());
            ImGui::CloseCurrentPopup();
            if (A.screen == App::PLAYING) leaveGame();
            A.screen = App::ONLINE;
            startJoin(in.code, false);
        }
        ImGui::SameLine();
        if (ui::soft("Bỏ qua", ImVec2((cw - 10) / 2, 42))) { g_invites.erase(g_invites.begin()); ImGui::CloseCurrentPopup(); }
        ImGui::EndPopup();
    }
}

/** Hộp tạo phòng: tên phòng, mật khẩu, độ trễ (createRoomDialog bên Android). */
static void uiCreateRoomDialog() {
    if (g_createDlg) { ImGui::OpenPopup("Tạo phòng###crt"); g_createDlg = false; }
#ifdef FBA_IOS
    ImVec2 view = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(480.f, view.x - 20), 0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(view.x - 20, view.y - 24));
#else
    ImGui::SetNextWindowSize(ImVec2(480, 0));
#endif
    if (!ImGui::BeginPopupModal("Tạo phòng###crt", nullptr, ImGuiWindowFlags_NoResize)) return;
    float cw = ImGui::GetContentRegionAvail().x;
    ui::textCol(ui::SUB, "Game");
#ifdef FBA_IOS
    ImGui::TextWrapped("%s\n%s.zip", g_createRom.title.c_str(), g_createRom.set.c_str());
#else
    ui::badge((g_createRom.title + "  ·  " + g_createRom.set + ".zip").c_str(), ui::BLUE_BG, ui::BLUE_FG);
#endif
    ui::textCol(ui::SUB, "Tên phòng");
    ui::input("##rt", "tên phòng", g_roomTitle, sizeof g_roomTitle, cw);
#ifdef FBA_IOS
    ui::subText("Mật khẩu (để trống = ai cũng vào được)");
#else
    ui::textCol(ui::SUB, "Mật khẩu (để trống = ai cũng vào được)");
#endif
    ui::input("##rp", "không bắt buộc", g_roomPass, sizeof g_roomPass, cw);
#ifdef FBA_IOS
    ui::subText("Độ trễ phím (khung hình): mạng chậm thì tăng lên");
#else
    ui::textCol(ui::SUB, "Độ trễ phím (khung hình): mạng chậm thì tăng lên");
#endif
    const int ds[] = {2, 3, 4, 5, 6};
    for (int i = 0; i < 5; ++i) {
#ifdef FBA_IOS
        if (i && cw >= 390) ImGui::SameLine(0, 6);
#else
        if (i) ImGui::SameLine(0, 6);
#endif
        ImGui::PushID(i);
        if (ui::chip(ds[i] == 3 ? "3 (khuyên dùng)" : std::to_string(ds[i]).c_str(), g_roomDelay == ds[i], ImVec2(ds[i] == 3 ? 150 : 52, 34))) g_roomDelay = ds[i];
        ImGui::PopID();
    }
    ui::subText("Phòng chơi ngay một mình. Ai vào phòng sẽ thành PL2 (bỏ xu là chơi), người sau nữa là PL3, PL4.");
    if (!g_inviteUid.empty()) { ImGui::PushTextWrapPos(); ui::textCol(ui::HEAD, "Tạo phòng xong sẽ tự gửi lời mời tới %s.", g_inviteName.c_str()); ImGui::PopTextWrapPos(); }
    if (isFightingGame(joinPath(A.base, "data"), g_createRom.set, A.db.get(g_createRom.set) ? A.db.get(g_createRom.set)->parent : ""))
        ui::subText("Game đối kháng: máy chủ tự ghi trận để xem lại (tab Xem lại).");
    ImGui::Dummy(ImVec2(0, 4));
#ifdef FBA_IOS
    float actionWidth = cw;
#else
    float actionWidth = (cw - 10) / 2;
#endif
    if (ui::orange(g_inviteUid.empty() ? "Tạo & chơi ngay" : "Tạo phòng & mời", ImVec2(actionWidth, 42))) {
        ImGui::CloseCurrentPopup();
        RomEntry r = g_createRom;
        std::string t = trim(g_roomTitle);
        ImGui::EndPopup();
        createRoom(r, t.empty() ? r.title : t, trim(g_roomPass), g_roomDelay);
        return;
    }
#ifndef FBA_IOS
    ImGui::SameLine();
#endif
    if (ui::soft("Huỷ", ImVec2(actionWidth, 42))) { g_inviteUid.clear(); ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup();
}

static void openCreateDialog(const RomEntry& r) {
    g_createRom = r;
    strncpy(g_roomTitle, r.title.c_str(), sizeof g_roomTitle - 1);
    g_roomPass[0] = 0;
    g_createDlg = true;
}

// ---------------------------------------------------------------- xem lại trận
static char g_repQuery[64] = "";
static bool g_repMine = false;

static void loadReplays(bool more) {
    A.cloud.list(trim(g_repQuery), g_repMine ? A.lobby.me().uid : "", more ? (int)A.cloud.items().size() : 0);
}

static void uiReplaysTab() {
    if (!A.cloud.loadedOnce() && !A.cloud.loading()) loadReplays(false);
    bool go = ui::input("##rq", "Tìm game / người chơi", g_repQuery, sizeof g_repQuery, 320, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (ui::chip(g_repMine ? "✓ Của tôi" : "Của tôi", g_repMine, ImVec2(110, 38))) { g_repMine = !g_repMine; go = true; }
    ImGui::SameLine();
    if (ui::soft("↻ Làm mới", ImVec2(120, 38))) go = true;
    if (go) loadReplays(false);
    auto items = A.cloud.items();
    ImGui::BeginChild("reps", ImVec2(0, 0));
    std::string err = A.cloud.error();
    if (!err.empty()) ui::subText("Không tải được danh sách: %s", err.c_str());
    if (A.cloud.loading() && items.empty()) ui::subText("Đang tải danh sách trận…");
    else if (items.empty() && err.empty())
        ui::subText(trim(g_repQuery).empty() && !g_repMine ? "Chưa có trận nào được lưu. Hãy chơi 1 trận game đối kháng online!" : "Không có trận nào phù hợp.");
    for (size_t i = 0; i < items.size(); ++i) {
        auto& it = items[i];
        ImGui::PushID((int)i);
        ui::beginCard("rp", ImVec2(-6, 0), ui::BG, ui::LINE, 12);
        ImVec2 c0 = ImGui::GetCursorPos();
        ImGui::BeginGroup();
        ui::textCol(ui::TEXT, "%s", it.title.empty() ? it.game.c_str() : it.title.c_str());
        ImGui::PushFont(ui::fontSmall());
        ui::textCol(ui::SUB, "%s.zip  ·  %s  ·  dài %s", it.game.c_str(), replayDate(it.date).c_str(), replayClock(it.seconds()).c_str());
        ImGui::PopFont();
        // người chơi: ảnh + tên, chữ VS cam ở giữa
        for (size_t k = 0; k < it.players.size(); ++k) {
            if (k) { ImGui::SameLine(0, 8); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 5); ui::textCol(0xE8833A, "VS"); ImGui::SameLine(0, 8); }
            ImVec2 sp = ImGui::GetCursorScreenPos();
            ui::avatar(it.players[k].avatar, it.players[k].name, 28, false);
            ImGui::SameLine(0, 6);
            ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, sp.y + 4));
            ui::textCol(ui::HEAD, "%s", it.players[k].name.c_str());
        }
        ImGui::EndGroup();
        float gh = ImGui::GetItemRectSize().y;
        float cw = ImGui::GetContentRegionAvail().x;
        float by = c0.y + std::max(0.f, (gh - 40) * .5f);
        bool busy = A.cloud.fetching();
        if (busy) ImGui::BeginDisabled();
        ImGui::SetCursorPos(ImVec2(c0.x + cw - 290, by));
        if (ui::orange("▶  Xem", ImVec2(130, 40))) { A.repExport = false; A.cloud.fetch(joinPath(A.base, "replays"), it); toast("Đang tải trận đấu…"); }
#ifdef _WIN32
        ImGui::SetCursorPos(ImVec2(c0.x + cw - 150, by));
        if (ui::blue("Xuất video", ImVec2(150, 40))) { A.repExport = true; A.cloud.fetch(joinPath(A.base, "replays"), it); toast("Đang tải trận đấu…"); }
#endif
        if (busy) ImGui::EndDisabled();
        ImGui::SetCursorPos(ImVec2(c0.x, std::max(c0.y + gh, by + 40)));
        ImGui::Dummy(ImVec2(0, 0));
        ui::endCard();
        ImGui::PopID();
    }
    if ((int)items.size() < A.cloud.total()) {
        std::string t = A.cloud.loading() ? std::string("Đang tải…") : "Xem thêm (" + std::to_string(A.cloud.total() - (int)items.size()) + ")";
        if (ui::soft(t.c_str(), ImVec2(-6, 40)) && !A.cloud.loading()) loadReplays(true);
    }
    ImGui::EndChild();
}
