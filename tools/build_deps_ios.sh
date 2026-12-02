#!/bin/bash
# Dựng SDL2 + opus cho iOS (arm64) vào deps/ — chạy trên máy Mac (hoặc GitHub Actions macOS).
set -e
cd "$(dirname "$0")/.."
ROOT=$PWD
DEPS=$ROOT/deps
WORK=${WORK:-$ROOT/.work}
mkdir -p "$DEPS/lib" "$DEPS/include" "$WORK"
MIN=14.0

# ---- SDL2 (dự án Xcode có sẵn trong mã nguồn SDL)
if [ ! -f "$DEPS/lib/libSDL2.a" ]; then
  [ -d "$WORK/SDL" ] || git clone --depth 1 -b release-2.30.9 https://github.com/libsdl-org/SDL.git "$WORK/SDL"
  xcodebuild -project "$WORK/SDL/Xcode/SDL/SDL.xcodeproj" -target "Static Library-iOS" -configuration Release \
    -sdk iphoneos ARCHS=arm64 IPHONEOS_DEPLOYMENT_TARGET=$MIN SYMROOT="$WORK/sdlbuild" BUILD_DIR="$WORK/sdlbuild" \
    CODE_SIGNING_ALLOWED=NO -quiet
  cp "$(find "$WORK/sdlbuild" -name libSDL2.a | head -1)" "$DEPS/lib/"
  mkdir -p "$DEPS/include/SDL2"
  cp "$WORK/SDL/include/"*.h "$DEPS/include/SDL2/"
fi

# ---- opus (voice)
if [ ! -f "$DEPS/lib/libopus.a" ]; then
  [ -d "$WORK/opus" ] || git clone --depth 1 -b v1.5.2 https://github.com/xiph/opus.git "$WORK/opus"
  cmake -S "$WORK/opus" -B "$WORK/opusbuild" -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_ARCHITECTURES=arm64 \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=$MIN -DCMAKE_BUILD_TYPE=Release -DOPUS_BUILD_PROGRAMS=OFF -DOPUS_BUILD_TESTING=OFF \
    -DCMAKE_INSTALL_PREFIX="$WORK/opusinst"
  cmake --build "$WORK/opusbuild" --config Release -j 4
  cmake --install "$WORK/opusbuild" --config Release
  cp "$WORK/opusinst/lib/libopus.a" "$DEPS/lib/"
  cp -R "$WORK/opusinst/include/opus" "$DEPS/include/"
  cp "$WORK/opusinst/include/opus/"*.h "$DEPS/include/"
fi
echo "Xong deps: $DEPS"
