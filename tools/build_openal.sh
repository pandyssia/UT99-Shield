#!/usr/bin/env bash
# Builds OpenAL Soft for the Shield and puts libopenal.so where Gradle packages it.
# Usage: tools/build_openal.sh <NDK r27 folder> <folder with cmake and ninja>
# Runs on Linux (GitHub Actions) and in Git Bash on Windows.
set -euo pipefail
NDK=$1
BIN=$2
VERSION=1.25.2
COMMIT=b2c48f7718ef3fcf67921a8b6534c4914e328970
case "$(uname -s)" in
  Linux) HOST=linux-x86_64; native() { echo "$1"; } ;;
  *) HOST=windows-x86_64; native() { cygpath -m "$1"; } ;;
esac
ROOT=$(native "$(cd "$(dirname "$0")/.." && pwd)")
WORK=$(native "$(mktemp -d)")
LLVM="$NDK/toolchains/llvm/prebuilt/$HOST/bin"
trap 'rm -rf "$WORK"' EXIT

git init -q "$WORK/src"
git -C "$WORK/src" fetch -q --depth 1 https://github.com/kcat/openal-soft.git "$COMMIT"
git -C "$WORK/src" checkout -q FETCH_HEAD
# Lets the game change the headphone method without a restart.
git -C "$WORK/src" apply --ignore-whitespace "$ROOT/tools/openal-hrtf-mode.patch"

"$BIN/cmake" -S "$WORK/src" -B "$WORK/build" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$BIN/ninja" \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=armeabi-v7a -DANDROID_PLATFORM=android-24 -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_FLAGS="-mcpu=cortex-a15 -mfpu=neon-vfpv4" \
  -DCMAKE_CXX_FLAGS="-mcpu=cortex-a15 -mfpu=neon-vfpv4" \
  -DCMAKE_CXX_FLAGS_RELEASE="-O3 -DNDEBUG" \
  -DALSOFT_UTILS=OFF -DALSOFT_EXAMPLES=OFF -DALSOFT_TESTS=OFF -DALSOFT_INSTALL=OFF \
  -DALSOFT_BACKEND_OPENSL=OFF -DALSOFT_BACKEND_OBOE=OFF -DALSOFT_BACKEND_WAVE=OFF \
  -DALSOFT_REQUIRE_NEON=ON -DALSOFT_EMBED_HRTF_DATA=ON -DALSOFT_STL_HARDENING=None
if ! "$BIN/cmake" --build "$WORK/build" > "$WORK/build.log" 2>&1; then
  grep -E "error:|undefined" "$WORK/build.log" | head -20 | while IFS= read -r l; do echo "::error::${l:0:400}"; done
  tail -n 60 "$WORK/build.log"
  exit 1
fi

OUT="$ROOT/app/src/main/jniLibs/armeabi-v7a"
"$LLVM/llvm-strip" --strip-unneeded \
  -o "$OUT/libopenal.so" "$WORK/build/libopenal.so"
"$LLVM/llvm-readelf" -d "$OUT/libopenal.so" | grep -E "NEEDED|SONAME"

# LGPL: the license and the source location travel with the library.
LIC="$ROOT/app/src/main/assets/licenses"
mkdir -p "$LIC"
cp "$WORK/src/COPYING" "$LIC/openal-soft-COPYING.txt"
echo "OpenAL Soft $VERSION with the change below. Source: https://github.com/kcat/openal-soft/tree/$COMMIT" > "$LIC/openal-soft-SOURCE.txt"
cat "$ROOT/tools/openal-hrtf-mode.patch" >> "$LIC/openal-soft-SOURCE.txt"
ls -l "$OUT/libopenal.so"
