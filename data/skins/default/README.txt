SKIN PHÍM ẢO - FBA Online
=========================
Skin mặc định: app/src/main/assets/skins/default/ (thay ảnh rồi build lại).
Skin đi kèm khác: app/src/main/assets/skins/<tên>/ => app chép ra /sdcard/fba/.skin/<tên>/.
Skin thêm: /sdcard/fba/.skin/<Tên skin>/  — tên thư mục = tên skin. Ảnh thiếu sẽ lấy từ skin mặc định.
Mọi nút đều lấy từ ảnh skin, chữ / ký hiệu vẽ sẵn trong ảnh (app không tự vẽ).
Ảnh khi đang bấm có đuôi _P (không có thì app tự làm tối ảnh thường).
Ảnh bổ sung cho mọi lõi được tạo bằng tools/gen_skin_extra.py (không ghi đè ảnh đã có; --force để tạo lại).

DÙNG CHUNG MỌI LÕI
  ANALOG.png / ANALOG_2.png       đế + núm cần gạt (cần hướng, 2 cần analog PS1/PS2/Dreamcast)
  BUTTON_DPAD.png                 phím 4 hướng (chữ thập) khi chọn "Phím 4 hướng"
  BUTTON_DPAD_UP/DOWN/LEFT/RIGHT.png, BUTTON_DPAD_UPLEFT/UPRIGHT/DOWNLEFT/DOWNRIGHT.png   hướng đang bấm
  BUTTON_START, BUTTON_MENU, BUTTON_COIN (bỏ xu), BUTTON_SELECT (máy console) (+ _P)
  BUTTON_PLAYER.png, BUTTON_PLAYER2..4.png   nút đổi người chơi
  BUTTON_TURBO.png / BUTTON_TURBO_P.png      công tắc AUTO (auto click) tắt / bật
  BUTTON_MACRO.png (+ _P)         nền nút macro (app ghi tên macro do người chơi đặt)
  BUTTON_BLANK.png (+ _P)         nút trống: nền phím gộp ghép hình, nút có chữ lạ

NÚT BẮN THEO LÕI (hình tròn, vuông)
  Arcade FBNeo / MAME   BUTTON_A..F
  NES                   BUTTON_A, BUTTON_B, BUTTON_TA, BUTTON_TB (bắn liên tục)
  SNES                  BUTTON_A, B, X, Y, L1, R1
  Dreamcast             BUTTON_A, B, X, Y, L1, R1 (cò L / R)
  Naomi / Atomiswave    BUTTON_1..6
  PS1 / PS2             BUTTON_TRIANGLE, BUTTON_CIRCLE, BUTTON_CROSS, BUTTON_SQUARE, BUTTON_L1, R1, L2, R2
  OpenBOR               BUTTON_OB_1 (Đánh), BUTTON_OB_2 (Nhảy), BUTTON_OB_3 (Chiêu), BUTTON_OB_4 (Đòn 2)

PHÍM GỘP
  button_ab.png ... button_abcdef.png (+ _P) — chữ thường theo thứ tự a..f, dùng khi các nút đang ghi chữ A–F (arcade).
  Lõi khác (PS, SNES, OpenBOR…) hoặc phím gộp có Start / Xu: app ghép ảnh nhỏ của từng nút lên BUTTON_BLANK.

Tuỳ chọn (file skin.ini trong thư mục skin):
  text=1              ép app ghi thêm chữ lên mọi nút
  textColor=#FFFFFF   màu chữ app ghi (tên macro…)
