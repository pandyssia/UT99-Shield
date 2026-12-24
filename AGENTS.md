# UT99-Shield: agent guide

if using adb to control tablet, turn screen off if not testing, turn screen on before running tests. it only gains charge if screen is off.


Unreal Tournament (ut99dc Unreal Engine 1 + SDL2 + OpenGL ES) for the **NVIDIA Shield Tablet / Shield Tablet K1** (Tegra K1, Cortex-A15, 32-bit `armeabi-v7a`) on Android 7.0 (API 24). Denver-based K1 devices are out of scope.

Before writing, tuning or reviewing rendering, performance, threading, audio or native build code, read `docs/k1/K1-GUIDE.md` and open only the file its table points to.

Other docs, open only when needed: `docs/port-notes.md` (changes made, measurements, open issues), `BUILD-FLAVORS.md`, `docs/CYRILLIC_LOCALIZATION.md`, `docs/openal-soft.md` (sound engine replacement study).

---

## 0. Project guide

### Code map (`third_party/ut99dc/Source` unless noted)
| Area | Path |
|---|---|
| Game loop | `Engine/Src/UnGame.cpp` (`UGameEngine::Tick`) |
| Meshes and lighting | `Render/Src/UnMeshRnLOD.h` (bots), `UnMeshRn.cpp`, `UnLight.cpp` |
| GL driver | `NOpenGLESDrv/` |
| Window, input, swap | `NSDLDrv/Src/NSDLViewport.cpp` |
| Render-thread hooks | `Core/Inc/UT99Hooks.h` |
| Audio | `Audio/Src/` |
| Menus (`UMenu.u`) | `tools/build_umenu.py`; never edit the binary by hand (`docs/port-notes.md`) |
| Native build and tuning options | `app/src/main/cpp/CMakeLists.txt` |
| Android launcher and data import | `app/src/main/java/com/ast/ut99/` |

### Rules for GL code (the render thread depends on them)
- `UT99GLThread.h` redirects the driver's GL calls into a queue. It must stay the last include.
- A GL function without a proxy there runs on the game thread, which does not own the context. Add a proxy, or call `UT99GLAcquire()` first.
- Anything that needs a return value (shader setup, `glGet*`, `glReadPixels`) or deletes objects calls `UT99GLAcquire()` first.
- Pointer arguments must be copied (`UT99GLCopy`): callers reuse their buffers.
- Make texture names with `UT99GLGenTexture()`.
- Only the driver calls GL. The viewport reaches the thread through `UT99Hooks.h`.
- On pause, the context must be back on the game thread before SDL backs it up (the event watch in `UT99GLThread.cpp`). Test Home and resume after touching this.

### Build, install, test
- Build locally: `bash tools/build_local.sh`, APK in `dist/` (`docs/local-build.md`). It makes a separate test app, `com.ast.ut99.dev`.
- GitHub Actions also builds (`.github/workflows/build.yml`), which signs the APK and uploads the `UT99-Shield-apk` artifact. Compiler errors appear as annotations. A new push cancels the running build.
- Work is pushed to `master` on `origin` (`pandyssia/UT99-Shield`). `upstream` is `Andiweli/UT99-Android`.
- Downloading the artifact needs the owner's GitHub sign-in: ask them to place `UT99-Shield-apk.zip` in the repo root. Extract it into a new folder outside the repo, then `adb install -r`.
- `adb` is at `platform-tools/adb.exe` (local, not in git). In Git Bash, set `MSYS_NO_PATHCONV=1` for device paths.
- Package `com.ast.ut99`; the game runs in process `com.ast.ut99:game`.
- Engine log on the device: `/sdcard/Android/data/com.ast.ut99/files/UT99/System/UT99Android.log`. Off by default except critical errors; `setprop debug.ut99.log 1` to enable.
- Runtime switches are `debug.ut99.*` system properties (`docs/port-notes.md`). Restart the game after `setprop`.

### Source conventions
- Keep each file's line endings (many are CRLF). Some engine files are not valid UTF-8; do not re-encode them.
- `clock()`/`unclock()` engine timers are compiled out (`UT99_DISABLE_CLOCK`), so `stat` timings read 0.
- The K1-tuned build uses VFPv4 and IDIV; `-DUT99_SHIELD_K1_TUNE=OFF` is needed for older CPUs.
- `docs/k1/tools/k1_lint.py` also reports hits in vendored headers under `third_party/SDL2`; ignore those.
- No game data goes in the repo. A local Windows install is git-ignored; never `git add -A`.
- The game writes its `.ini` files without comments, so launcher code must not use a comment as its "already applied" marker.
- Game code is v400 (package version 68). Version 436 system packages must not replace it.
