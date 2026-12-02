# FBA Online cho iPhone / iPad (bản 1.0.0 thử nghiệm)

Dựng từ mã **bản PC** (C++, SDL2 + Dear ImGui), thêm phần riêng cho iOS: phím ảo cảm ứng, đường dẫn thư mục, tải mạng (NSURLSession), bàn phím ảo, vuốt để cuộn.
Lõi **FBNeo cùng commit + cùng bản sửa** với Android / PC (`core/FBNEO_REF`, `core/apply_patches.py`) → **chơi online chung phòng với Android và PC**.

## Đã có (mang qua từ Android / PC)
- Game arcade FBNeo (kov, kof, dino…), BIOS tự tải, tải game bằng tên + tự tải kèm `.dat` (romdata), RomData / tự nhận dạng ROM hack, IPS
- Chơi online: đăng nhập, sảnh, phòng, bạn bè, chat, mời, xem trận, **voice** (giữ nút micro), đổi vị trí PL1–4 (nút PL trên phím ảo), DIP / chơi lại / Cài đặt máy (F2) đồng bộ
- Cheat (5.960 file cheat đi kèm, đã làm sạch — không còn văng như kovplus), bản vá tải ngầm, xem lại trận
- Lưu / nạp trạng thái, auto click (nút AUTO), làm mịn Mượt / AI nhẹ, tỉ lệ màn hình
- **Phím ảo** giống Android: cần gạt, nút A–F theo số nút của game, BẮT ĐẦU / BỎ XU / MENU, PL, AUTO; **kéo thả từng nút, đổi cỡ từng nút, hoàn tác, mặc định** (Menu game → Chỉnh phím ảo); chỉnh độ rõ + kích thước; tự ẩn khi có tay cầm (tay cầm MFi / Xbox / PS qua Bluetooth dùng được luôn)
- **Game OpenBOR (.pak)** bằng lõi AnyBOR (giống Android): chép file .pak vào thư mục `roms/`, phím Đánh / Nhảy / Chiêu / Đòn 2, **bản vá full nhân vật** từ máy chủ (Vá 1 core / Vá full core). Chơi một mình; lưu nhanh chỉ nạp lại được trước khi thoát app
- Skin phím: Mặc định + FBA Online đi kèm, **tải skin từ máy chủ** (cùng thư mục Drive với Android, có bản zip thì tải 1 file), hoặc tự chép thư mục skin vào `skins/`

## Chưa có / không làm được
- Phím gộp, macro (bản PC gắn với bàn phím — cần làm nút riêng trên phím ảo)
- NES / SNES (cần thêm lõi — làm sau), PS1 / PS2 / Dreamcast (iOS cấm JIT)
- Xuất MP4, tự cập nhật trong app (iOS không cho: app báo có bản mới + mở link tải .ipa)
- Chạy nền lâu: thoát ra ngoài thì online có thể bị ngắt

## Thư mục trên iPhone
Ứng dụng **Tệp → Trên iPhone → FBA Online**: `roms/` (ROM .zip, `romdata/`), `saves/`, `skins/`, `fbapc.ini`.

## Cách build ra file .ipa (cần máy Mac — dùng máy Mac miễn phí của GitHub)
1. Tạo kho (repository) **riêng tư** trên GitHub, đẩy toàn bộ thư mục `FbaIOS` lên (nhánh `main`).
2. Vào tab **Actions** → **iOS build** → **Run workflow** (hoặc tự chạy mỗi lần đẩy code).
3. Lần đầu mất ~40–60 phút (dựng lõi FBNeo, SDL2, opus); các lần sau ~10 phút (lõi được lưu đệm).
4. Xong: mở lần chạy → mục **Artifacts** → tải `FbaOnline-ipa` (giải nén ra `FbaOnline.ipa`).
5. Cài bằng **Sideloadly** (Windows / Mac) với Apple ID — xem hướng dẫn cài.

Có máy Mac thì chạy tay: `tools/build_deps_ios.sh && tools/build_core_ios.sh`, rồi
`cmake -S . -B build -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0`,
`cmake --build build --config Release -- -sdk iphoneos CODE_SIGNING_ALLOWED=NO`, `tools/package_ipa.sh` → `dist/FbaOnline.ipa`.

## Chạy thử giao diện trên Linux (không cần iPhone)
`cmake -S . -B simb -DFBA_IOS_SIM=ON -DOPUS_INCLUDE=… -DOPUS_LIB=…` rồi chạy với `FBA_SIM_BUNDLE`, `FBA_SIM_DOCS`, `FBA_SIM_W/H` (844 x 390 = iPhone ngang),
`FBA_SIM_AUTOPLAY=<game>`, `FBA_SHOT=<file.bmp>` để chụp màn hình kiểm tra bố cục.

## Cập nhật cho người dùng iOS
Sheet thêm ô `iosVersion`, `iosIpa` (link tải .ipa), `iosNotes` → app báo "Có bản mới" + nút mở link tải.
Người dùng tải .ipa rồi cài đè bằng Sideloadly (cùng Apple ID): ROM, save, cài đặt giữ nguyên.
