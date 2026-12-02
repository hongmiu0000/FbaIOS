#!/bin/bash
# Dựng lõi FBNeo cho iOS (fbneo_libretro.framework) CÙNG commit + bản sửa với Android / PC (chơi online chéo không lệch).
# iOS không cho nạp thư viện rời => lõi đóng thành framework nằm trong app (Frameworks/), được ký cùng app.
set -e
cd "$(dirname "$0")/.."
ROOT=$PWD
REF=$(cat core/FBNEO_REF)
WORK=${WORK:-$ROOT/.work}
W=$WORK/FBNeo
OUT=$ROOT/deps/fbneo_libretro.framework
mkdir -p "$WORK"
if [ ! -d "$W/.git" ]; then git clone --filter=blob:none https://github.com/libretro/FBNeo.git "$W"; fi
git -C "$W" fetch origin "$REF" || true
git -C "$W" reset --hard "$REF"
git -C "$W" clean -fdq src/dep/generated || true
python3 core/apply_patches.py "$W"
# Makefile mặc định iOS 8.0 (Xcode mới không còn hỗ trợ) => 14.0
sed -i '' 's/-miphoneos-version-min=8.0/-miphoneos-version-min=14.0/' "$W/src/burner/libretro/Makefile"
make -C "$W/src/burner/libretro" -j"$(sysctl -n hw.ncpu)" platform=ios-arm64
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$W/src/burner/libretro/fbneo_libretro_ios.dylib" "$OUT/fbneo_libretro"
install_name_tool -id @rpath/fbneo_libretro.framework/fbneo_libretro "$OUT/fbneo_libretro"
cat > "$OUT/Info.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>fbneo_libretro</string>
<key>CFBundleIdentifier</key><string>com.fba.online.fbneo</string>
<key>CFBundleName</key><string>fbneo_libretro</string>
<key>CFBundlePackageType</key><string>FMWK</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleSupportedPlatforms</key><array><string>iPhoneOS</string></array>
<key>MinimumOSVersion</key><string>14.0</string>
</dict></plist>
PL
echo "Xong lõi: $OUT (commit $REF)"
