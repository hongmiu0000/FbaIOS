#!/bin/bash
# Dựng lõi FBAO cho iOS (fbao_libretro.framework): CÙNG commit FBNeo + bản vá thường (apply_patches.py)
# + bản vá FBAO khoá IGW (apply_igw_experimental.py) — giống hệt Android / PC (đổi thì đổi cả 3).
# iOS không nạp thư viện rời => lõi đóng thành framework trong app (Frameworks/), ký cùng app.
# Dùng thư mục clone RIÊNG (.work/FBNeo_fbao) để không đụng lõi thường (.work/FBNeo).
set -e
cd "$(dirname "$0")/.."
ROOT=$PWD
REF=$(cat core/FBNEO_REF)
WORK=${WORK:-$ROOT/.work}
W=$WORK/FBNeo_fbao
OUT=$ROOT/deps/fbao_libretro.framework
mkdir -p "$WORK"
if [ ! -d "$W/.git" ]; then git clone --filter=blob:none https://github.com/libretro/FBNeo.git "$W"; fi
git -C "$W" fetch origin "$REF" || true
git -C "$W" reset --hard "$REF"
git -C "$W" clean -fdq src/dep/generated || true
python3 core/apply_patches.py "$W"
python3 core/apply_igw_experimental.py "$W"   # thêm driver FBAO + khoá IGW (handshake FBA_ENV_AUTH)
# Makefile mặc định iOS 8.0 (Xcode mới không còn hỗ trợ) => 14.0
sed -i '' 's/-miphoneos-version-min=8.0/-miphoneos-version-min=14.0/' "$W/src/burner/libretro/Makefile"
make -C "$W/src/burner/libretro" -j"$(sysctl -n hw.ncpu)" platform=ios-arm64
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$W/src/burner/libretro/fbneo_libretro_ios.dylib" "$OUT/fbao_libretro"
install_name_tool -id @rpath/fbao_libretro.framework/fbao_libretro "$OUT/fbao_libretro"
cat > "$OUT/Info.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>fbao_libretro</string>
<key>CFBundleIdentifier</key><string>com.fba.online.fbao</string>
<key>CFBundleName</key><string>fbao_libretro</string>
<key>CFBundlePackageType</key><string>FMWK</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleSupportedPlatforms</key><array><string>iPhoneOS</string></array>
<key>MinimumOSVersion</key><string>14.0</string>
</dict></plist>
PL
echo "Xong lõi FBAO: $OUT (commit $REF)"
