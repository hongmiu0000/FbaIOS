#!/bin/bash
# Dựng lõi OpenBOR (AnyBOR, kho hongmiu0000/AnyBOR-libretro — cùng nguồn với lõi Android) cho iPhone
# => deps/anybor_libretro.framework (app dlopen, ký cùng app như lõi FBNeo).
# Chạy trên máy Mac (GitHub Actions macos-15). Không sửa kho AnyBOR: tải về .work/AnyBOR rồi vá bằng ios_patch.py.
set -e
cd "$(dirname "$0")/../.."
ROOT=$PWD
REF=$(cat core/anybor/ANYBOR_REF)
WORK=${WORK:-$ROOT/.work}
W=$WORK/AnyBOR
OUT=$ROOT/deps/anybor_libretro.framework
mkdir -p "$WORK"
if [ ! -d "$W/.git" ]; then git clone --filter=blob:none https://github.com/hongmiu0000/AnyBOR-libretro.git "$W"; fi
git -C "$W" fetch origin "$REF" || true
git -C "$W" reset --hard "$REF"
git -C "$W" clean -fdxq
python3 core/anybor/ios_patch.py "$W"

export IOS_SDK=$(xcrun --sdk iphoneos --show-sdk-path)
# vài bước chỉ dùng CPPFLAGS (vd libpng: pnglibconf.out chạy bộ tiền xử lý không kèm CFLAGS) => không có -isysroot
# => "sys/types.h not found". SDKROOT = thư mục SDK mặc định cho mọi lần gọi clang.
export SDKROOT=$IOS_SDK
export CC=$(xcrun --sdk iphoneos -f clang) CXX=$(xcrun --sdk iphoneos -f clang++)
export AR=$(xcrun -f ar) RANLIB=$(xcrun -f ranlib) STRIP=$(xcrun -f strip) LD=$(xcrun -f ld) NM=$(xcrun -f nm)
export IPHONEOS_DEPLOYMENT_TARGET=14.0
unset MACOSX_DEPLOYMENT_TARGET
export NUMPROC=$(sysctl -n hw.ncpu)
echo "SDK: $IOS_SDK"
# thư viện phụ dựng kiểu cross (host khác build => configure không chạy thử chương trình iOS trên Mac)
(cd "$W" && python3 tools/build.py --target ios-arm64 --platform ios-arm64 \
    --configure-host aarch64-apple-darwin --configure-build x86_64-apple-darwin)

DYLIB=$(ls "$W"/.build/dist/ios-arm64/anybor_libretro.dylib 2>/dev/null || find "$W" -name anybor_libretro.dylib -path "*ios-arm64*" | head -1)
[ -f "$DYLIB" ] || { echo "Không thấy anybor_libretro.dylib"; exit 1; }
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$DYLIB" "$OUT/anybor_libretro"
install_name_tool -id @rpath/anybor_libretro.framework/anybor_libretro "$OUT/anybor_libretro"
codesign --force --sign - "$OUT/anybor_libretro" || true
cat > "$OUT/Info.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>anybor_libretro</string>
<key>CFBundleIdentifier</key><string>com.fba.online.anybor</string>
<key>CFBundleName</key><string>anybor_libretro</string>
<key>CFBundlePackageType</key><string>FMWK</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleSupportedPlatforms</key><array><string>iPhoneOS</string></array>
<key>MinimumOSVersion</key><string>14.0</string>
</dict></plist>
PL
otool -l "$OUT/anybor_libretro" | grep -A4 LC_BUILD_VERSION | head -6 || true
echo "Xong lõi OpenBOR: $OUT (AnyBOR $REF)"
