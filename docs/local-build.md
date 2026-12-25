# Local build (Windows, Git Bash)

`bash tools/build_local.sh` builds the APK into `dist/` (not in git). Add `--openal` to rebuild `libopenal.so` too (about 50 s); it is built automatically if missing.

- Result: a separate app, `com.ast.ut99.dev` (shown as "Unreal Tournament", like the release app), signed with this PC's debug key (`~/.android/debug.keystore`). It installs next to `com.ast.ut99`. Gradle property: `-Put99Dev`.
- Full Gradle log: `dist/build.log`.
- Launcher activity and process names keep the `com.ast.ut99` class prefix; the process is `com.ast.ut99.dev:game`.
- Data folder: `/sdcard/Android/data/com.ast.ut99.dev/files/UT99`.

Tools, in `UT99_TOOLS` (default `D:/Recomp/android-tools`, shared with other projects):

| Path | What |
|---|---|
| `jdk17/jdk-17*` | Temurin 17; Gradle 8.7 does not run on Java 25 |
| `sdk` | platform 35, build-tools 34.0.0, `ndk/27.3.13750724` (a junction to `android-ndk-r27d`), `cmake/3.22.1` |
| `android-ndk-r27d` | The compiler for the game and OpenAL Soft (Clang 18) |

`sdkmanager` on Windows: `cmd` splits package names at `;`. List them in a file and use `--package_file`.

This is the only build: GitHub Actions is no longer used, and there are no published releases.

## Unattended test match

`debug.ut99.map` (test app only) starts in a map: `setprop debug.ut99.map DM-Liandri.unr`. For bots, set `InitialBots` under `[Botpack.DeathMatchPlus]` in the test app's `AndroidUT99.ini`.
