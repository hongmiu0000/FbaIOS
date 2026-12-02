# FBA Online iOS – ghi chú dự án

> **Luôn trả lời bằng tiếng Việt.** Xem thêm README.md.

- Mã chép từ **FbaPC** (`src/`, `data/`, `third_party/imgui|miniz|stb`), phần iOS nằm trong `#ifdef FBA_IOS` + `src/ios/`:
  - `ios_plat.mm`: `exeDir()` = thư mục tài nguyên app (read-only), `docsDir()` = Documents (ROM, save, cài đặt), `httpGet/httpDownload` bằng NSURLSession, `iosOpenUrl`, `iosKeepAwake`.
  - `touchpad.*`: phím ảo (bố cục như `PadView.defaultLayout` Android, đơn vị = min(w,h)/360), ảnh từ skin (ANALOG, BUTTON_A..F, COIN/START/MENU, PLAYER, TURBO + `_P`). **Chỉnh phím ảo** (menu game > "Chỉnh phím ảo", giống Android): kéo để dời, chạm chọn nút rồi đổi cỡ (40–250%), độ rõ, Hoàn tác (40 bước), Mặc định, Xong => lưu `pad_layout_f<số nút bắn>` trong fbapc.ini (vị trí theo tỉ lệ màn hình + hệ số cỡ, `TouchPad::save/load`). Đang chỉnh: game tạm dừng (chơi một mình), hiện mọi nút kể cả PL.
  - `skinstore.*`: skin máy chủ (`?action=skins`, `zip`/`zsize` hoặc `?action=skin&name=` tải từng ảnh) => `Documents/skins/<tên>/` (+ `.server`).
  - `sim_plat.cpp`: bản chạy thử giao diện trên Linux (`-DFBA_IOS_SIM=ON`, biến môi trường `FBA_SIM_*`, `FBA_SHOT`).
- `main.cpp` iOS: giao diện vẽ trên **màn hình ảo cao 560 điểm** (`g_uiScale`, đặt `io.DisplaySize` trước `NewFrame`, đổi toạ độ chuột từ ngón tay), `touchScroll()` vuốt để cuộn, bàn phím iOS theo `io.WantTextInput`, chạm trúng phím ảo thì bỏ chuột giả lập (`g_mouseSwallow`), nền => tạm dừng (chơi một mình). Cài đặt: thẻ "Phím ảo cảm ứng" thay cột phím bàn phím; menu game bỏ Phím gộp / Macro / Gán phím.
- Lõi: `Frameworks/fbneo_libretro.framework/fbneo_libretro` (dlopen, ký cùng app). Dựng bằng `tools/build_core_ios.sh` (commit `core/FBNEO_REF` + `core/apply_patches.py` — **giữ giống Android/PC**, đổi thì đổi cả 3).
- Build: GitHub Actions `.github/workflows/ios.yml` (macos-15; macos-14 đã bị GitHub bỏ) => artifact `FbaOnline.ipa` chưa ký (Sideloadly ký).
- Cập nhật: Sheet `iosVersion` / `iosIpa` / `iosNotes`. `APP_VERSION` iOS = 1.0.0 (riêng với PC).
- Cheat đi kèm: `ios/cheats.zip` (đã làm sạch dòng trống trước "cheat" — lõi FBNeo sập nếu không) => bung vào app lúc đóng gói.
- **Chưa thử trên iPhone thật** (chỉ thử giao diện bằng bản Linux + lõi Linux).
