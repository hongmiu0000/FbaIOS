#!/bin/bash
# Gói FbaOnline.app (đã build bằng Xcode, chưa ký) + lõi + cheat + icon thành FbaOnline.ipa (ký lại bằng Sideloadly / AltStore).
set -e
cd "$(dirname "$0")/.."
ROOT=$PWD
APP=$(find "$ROOT/build" -type d -name FbaOnline.app -path "*Release-iphoneos*" | head -1)
[ -n "$APP" ] || { echo "Không thấy FbaOnline.app"; exit 1; }
mkdir -p "$APP/Frameworks"
rm -rf "$APP/Frameworks/fbneo_libretro.framework"
cp -R "$ROOT/deps/fbneo_libretro.framework" "$APP/Frameworks/"
# lõi FBAO (khoá IGW): dựng ở workflow (deps/) hoặc dựng tại đây nếu chưa có; hỏng thì .ipa vẫn ra (chỉ thiếu game FBAO)
if [ ! -f "$ROOT/deps/fbao_libretro.framework/fbao_libretro" ]; then
    bash "$ROOT/tools/build_core_fbao_ios.sh" || echo "::warning::Dựng lõi FBAO cho iOS bị lỗi — .ipa chưa có lõi FBAO"
fi
rm -rf "$APP/Frameworks/fbao_libretro.framework"
[ -f "$ROOT/deps/fbao_libretro.framework/fbao_libretro" ] && cp -R "$ROOT/deps/fbao_libretro.framework" "$APP/Frameworks/"
# lõi OpenBOR (AnyBOR): dựng ở đây (bước này chạy sau khi lưu đệm deps được khôi phục, ios.yml không cần sửa);
# dựng hỏng thì vẫn ra .ipa (chỉ thiếu game .pak) — xem log bước "Đóng gói .ipa"
if [ ! -f "$ROOT/deps/anybor_libretro.framework/anybor_libretro" ]; then
    bash "$ROOT/core/anybor/build_ios.sh" || echo "::warning::Dựng lõi OpenBOR (AnyBOR) cho iOS bị lỗi — .ipa chưa có lõi OpenBOR"
fi
rm -rf "$APP/Frameworks/anybor_libretro.framework"
[ -f "$ROOT/deps/anybor_libretro.framework/anybor_libretro" ] && cp -R "$ROOT/deps/anybor_libretro.framework" "$APP/Frameworks/"
# lõi NES (fceumm) + SNES (snes9x) + PS1 (pcsx_rearmed): dựng ở đây như OpenBOR; hỏng lõi nào thì .ipa chỉ thiếu lõi đó
for C in fceumm snes9x pcsx_rearmed; do
    if [ ! -f "$ROOT/deps/${C}_libretro.framework/${C}_libretro" ]; then
        bash "$ROOT/tools/build_console_ios.sh" $C || echo "::warning::Dựng lõi $C cho iOS bị lỗi — .ipa chưa có lõi này"
    fi
    rm -rf "$APP/Frameworks/${C}_libretro.framework"
    [ -f "$ROOT/deps/${C}_libretro.framework/${C}_libretro" ] && cp -R "$ROOT/deps/${C}_libretro.framework" "$APP/Frameworks/"
done
rm -rf "$APP/cheats"; unzip -q "$ROOT/ios/cheats.zip" -d "$APP"   # cheat .ini đã làm sạch (giống bản PC)
cp "$ROOT/ios/icons/"*.png "$APP/"
rm -rf "$ROOT/dist"; mkdir -p "$ROOT/dist/Payload"
cp -R "$APP" "$ROOT/dist/Payload/"
(cd "$ROOT/dist" && zip -qry FbaOnline.ipa Payload && rm -rf Payload)
ls -la "$ROOT/dist/FbaOnline.ipa"
