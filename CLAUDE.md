# FBA Online iOS – ghi chú dự án

> **Luôn trả lời bằng tiếng Việt.** Xem thêm README.md.

- Mã chép từ **FbaPC** (`src/`, `data/`, `third_party/imgui|miniz|stb`), phần iOS nằm trong `#ifdef FBA_IOS` + `src/ios/`:
  - `ios_plat.mm`: `exeDir()` = thư mục tài nguyên app (read-only), `docsDir()` = Documents (ROM, save, cài đặt), `httpGet/httpDownload` bằng NSURLSession, `iosOpenUrl`, `iosKeepAwake`.
  - `touchpad.*`: phím ảo (bố cục như `PadView.defaultLayout` Android, đơn vị = min(w,h)/360), ảnh từ skin (ANALOG, BUTTON_A..F, COIN/START/MENU, PLAYER, TURBO + `_P`). **Chỉnh phím ảo** (menu game > "Chỉnh phím ảo", giống Android): kéo để dời, chạm chọn nút rồi đổi cỡ (40–250%), độ rõ, Hoàn tác (40 bước), Mặc định, Xong => lưu `pad_layout_f<số nút bắn>` trong fbapc.ini (vị trí theo tỉ lệ màn hình + hệ số cỡ, `TouchPad::save/load`). Đang chỉnh: game tạm dừng (chơi một mình), hiện mọi nút kể cả PL.
  - `skinstore.*`: skin máy chủ (`?action=skins`, `zip`/`zsize` hoặc `?action=skin&name=` tải từng ảnh) => `Documents/skins/<tên>/` (+ `.server`).
  - `sim_plat.cpp`: bản chạy thử giao diện trên Linux (`-DFBA_IOS_SIM=ON`, biến môi trường `FBA_SIM_*`, `FBA_SHOT`).
- `main.cpp` iOS: giao diện vẽ trên **màn hình ảo cao 560 điểm** (`g_uiScale`, đặt `io.DisplaySize` trước `NewFrame`, đổi toạ độ chuột từ ngón tay), `touchScroll()` vuốt để cuộn, bàn phím iOS theo `io.WantTextInput`, chạm trúng phím ảo thì bỏ chuột giả lập (`g_mouseSwallow`), nền => tạm dừng (chơi một mình). Cài đặt: thẻ "Phím ảo cảm ứng" thay cột phím bàn phím; menu game bỏ Phím gộp / Macro / Gán phím.
- Lõi: `Frameworks/fbneo_libretro.framework/fbneo_libretro` (dlopen, ký cùng app). Dựng bằng `tools/build_core_ios.sh` (commit `core/FBNEO_REF` + `core/apply_patches.py` — **giữ giống Android/PC**, đổi thì đổi cả 3).
- **OpenBOR (.pak)** (12/2026): lõi AnyBOR từ kho `hongmiu0000/AnyBOR-libretro` (cùng nguồn lõi Android), commit ghim `core/anybor/ANYBOR_REF`. `core/anybor/build_ios.sh` tải về `.work/AnyBOR`, vá bằng `core/anybor/ios_patch.py` (đích `ios-arm64` trong tools/build.py, `-DOBOR_IOS=1`; arena **không cố định** — glue tìm chỗ trống căn 4 GiB rồi truyền qua `obor_boot_info.arena_base_ios` vì iPhone chỉ có ~9–13 GB địa chỉ; libco dùng hàm chuyển luồng hợp ngữ trong __TEXT vì iOS cấm mprotect EXEC) => `deps/anybor_libretro.framework`. **Không sửa kho AnyBOR.** Gọi từ `tools/package_ipa.sh` (dựng hỏng vẫn ra .ipa, chỉ thiếu lõi OpenBOR). Đổi `ANYBOR_REF` = đổi khoá lưu đệm deps (dựng lại cả FBNeo 1 lần).
  - App: `scanRoms` nhận `.pak` (`RomEntry::pak`), `Game::loadPak` (`Paths::openborCore`, saves = Documents/saves => `saves/AnyBOR/<game>/<engine>/Saves`, nhật ký `saves/openbor_log.txt`), nút Y/B/A/X = Đánh / Nhảy / Chiêu / Đòn 2 (ảnh `BUTTON_OB_1..4`, `TouchPad::setFireImages`), bố cục phím riêng `pad_layout_ob`, không online (lọc khỏi danh sách tạo phòng). Thẻ thông tin .pak (`uiPakInfo`): bản vá full nhân vật `app/savepatch.*` (giống SavePatch.kt: `?action=sav`, Vá 1 core / full core, `.bak`, dấu `.<tên>.fullchar`).
  - Save state OpenBOR chỉ nạp được trong cùng lần mở app (địa chỉ lõi/arena đổi mỗi lần mở).
- Build: GitHub Actions `.github/workflows/ios.yml` (macos-15; macos-14 đã bị GitHub bỏ) => artifact `FbaOnline.ipa` chưa ký (Sideloadly ký).
- Cập nhật: Sheet `iosVersion` / `iosIpa` / `iosNotes`. `APP_VERSION` iOS = 1.0.0 (riêng với PC).
- Cheat đi kèm: `ios/cheats.zip` (đã làm sạch dòng trống trước "cheat" — lõi FBNeo sập nếu không) => bung vào app lúc đóng gói.
- **Chưa thử trên iPhone thật** (chỉ thử giao diện bằng bản Linux + lõi Linux).
