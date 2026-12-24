#!/usr/bin/env bash
# Builds the APK on this Windows PC (Git Bash) and puts it in dist/.
# Usage: tools/build_local.sh [--openal]     --openal also rebuilds libopenal.so
# The result is a separate app, com.ast.ut99.dev, signed with the PC's debug key.
# Tools are expected in UT99_TOOLS (default D:/Recomp/android-tools); see docs/local-build.md.
set -euo pipefail
cd "$(dirname "$0")/.."
TOOLS=${UT99_TOOLS:-D:/Recomp/android-tools}
SDK="$TOOLS/sdk"
export JAVA_HOME=$(ls -d "$TOOLS"/jdk17/jdk-17* 2>/dev/null | tail -n1)
[ -x "$JAVA_HOME/bin/java" ] || { echo "Java 17 not found in $TOOLS/jdk17"; exit 1; }
export ANDROID_HOME="$SDK"
unset ANDROID_SDK_ROOT

if [ "${1:-}" = "--openal" ] || [ ! -f app/src/main/jniLibs/armeabi-v7a/libopenal.so ]; then
  bash tools/build_openal.sh "$TOOLS/android-ndk-r27d" "$SDK/cmake/3.22.1/bin"
fi

mkdir -p dist
LOG=dist/build.log
if ! ./gradlew --console=plain assembleNormalRelease -Put99Dev > "$LOG" 2>&1; then
  grep -E "error:|undefined|FAILED|went wrong" -A3 "$LOG" | head -40
  echo "Build failed; full log: $LOG"
  exit 1
fi

VERSION=$(sed -n "s/^ *versionName '\(.*\)'.*/\1/p" app/build.gradle | head -n1)
NAME="UT99-Shield-$VERSION-dev-$(git rev-parse --short HEAD)$(git diff --quiet HEAD || echo -dirty).apk"
cp "$(ls -t app/build/outputs/apk/normal/release/*.apk | head -n1)" "dist/$NAME"
"$JAVA_HOME/bin/java" -jar "$(ls "$SDK"/build-tools/*/lib/apksigner.jar | head -n1)" verify "dist/$NAME" && ls -l "dist/$NAME"
