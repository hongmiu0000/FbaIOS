#!/bin/bash
# Dựng lõi máy nhà cho iPhone: NES (libretro-fceumm) + SNES (libretro snes9x) + PS1 (PCSX ReARMed)
# => deps/<lõi>_libretro.framework (app dlopen, ký cùng app như lõi FBNeo). Các lõi chạy thông dịch, không cần JIT
# (PCSX ReARMed đích ios-arm64 tự đặt DYNAREC=0) => chạy được trên iPhone cài ngoài.
# Commit ghim: core/console/FCEUMM_REF, SNES9X_REF, PCSX_REARMED_REF. Chạy trên máy Mac (GitHub Actions macos-15).
# Cách dùng: bash tools/build_console_ios.sh [fceumm|snes9x|pcsx_rearmed]   (không ghi => dựng cả 3)
set -e
cd "$(dirname "$0")/.."
ROOT=$PWD
WORK=${WORK:-$ROOT/.work}
mkdir -p "$WORK" "$ROOT/deps"
export IOSSDK=$(xcrun --sdk iphoneos --show-sdk-path)

build_one() {   # $1 = tên lõi, $2 = kho git, $3 = file REF, $4 = thư mục chứa Makefile, $5 = tên Makefile
    local NAME=$1 URL=$2 REF=$(cat "$3") SUB=$4 MK=$5
    local W=$WORK/$NAME OUT=$ROOT/deps/${NAME}_libretro.framework
    if [ ! -d "$W/.git" ]; then git clone --filter=blob:none "$URL" "$W"; fi
    git -C "$W" fetch origin "$REF" || true
    git -C "$W" reset --hard "$REF"
    git -C "$W" clean -fdxq
    git -C "$W" submodule update --init --recursive --depth 1 || true
    # Makefile ghi iOS 5.0 / 8.0 (Xcode mới không còn hỗ trợ) => 14.0 giống app
    sed -i '' 's/-miphoneos-version-min=[0-9.]*/-miphoneos-version-min=14.0/g' "$W/$SUB/$MK"
    make -C "$W/$SUB" -f "$MK" -j"$(sysctl -n hw.ncpu)" platform=ios-arm64 IOSSDK="$IOSSDK"
    local DYLIB=$W/$SUB/${NAME}_libretro_ios.dylib
    [ -f "$DYLIB" ] || { echo "Không thấy $DYLIB"; return 1; }
    rm -rf "$OUT"; mkdir -p "$OUT"
    cp "$DYLIB" "$OUT/${NAME}_libretro"
    install_name_tool -id @rpath/${NAME}_libretro.framework/${NAME}_libretro "$OUT/${NAME}_libretro"
    codesign --force --sign - "$OUT/${NAME}_libretro" || true
    cat > "$OUT/Info.plist" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>${NAME}_libretro</string>
<key>CFBundleIdentifier</key><string>com.fba.online.${NAME}</string>
<key>CFBundleName</key><string>${NAME}_libretro</string>
<key>CFBundlePackageType</key><string>FMWK</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>CFBundleSupportedPlatforms</key><array><string>iPhoneOS</string></array>
<key>MinimumOSVersion</key><string>14.0</string>
</dict></plist>
PL
    echo "Xong lõi $NAME: $OUT (commit $REF)"
}

WHAT=${1:-all}
if [ "$WHAT" = all ] || [ "$WHAT" = fceumm ]; then
    build_one fceumm https://github.com/libretro/libretro-fceumm.git core/console/FCEUMM_REF . Makefile.libretro
fi
if [ "$WHAT" = all ] || [ "$WHAT" = snes9x ]; then
    build_one snes9x https://github.com/libretro/snes9x.git core/console/SNES9X_REF libretro Makefile
fi
if [ "$WHAT" = all ] || [ "$WHAT" = pcsx_rearmed ]; then
    build_one pcsx_rearmed https://github.com/libretro/pcsx_rearmed.git core/console/PCSX_REARMED_REF . Makefile.libretro
fi
