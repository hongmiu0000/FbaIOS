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
rm -rf "$APP/cheats"; unzip -q "$ROOT/ios/cheats.zip" -d "$APP"   # cheat .ini đã làm sạch (giống bản PC)
cp "$ROOT/ios/icons/"*.png "$APP/"
rm -rf "$ROOT/dist"; mkdir -p "$ROOT/dist/Payload"
cp -R "$APP" "$ROOT/dist/Payload/"
(cd "$ROOT/dist" && zip -qry FbaOnline.ipa Payload && rm -rf Payload)
ls -la "$ROOT/dist/FbaOnline.ipa"
