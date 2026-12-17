# UT99-Shield

Unreal Tournament (UT99) for the **NVIDIA Shield Tablet (Tegra K1, Android 7.0)**, tuned for smooth play with many bots on screen.

A fork of [Andiweli/UT99-Android](https://github.com/Andiweli/UT99-Android) (remote `upstream`), which is built on the ut99dc Unreal Engine 1 port (bundled in `third_party/`) and SDL2 / OpenGL ES.

> [!NOTE]
> Unofficial fan port. No game data included. You need your own legal copy of Unreal Tournament v1.400.
> Not affiliated with or endorsed by Epic Games. Non-commercial use only.

## Goal

Hold a stable frame rate when many bots are on screen. On the K1 the limit was the CPU, not the GPU: the engine ran game logic and OpenGL submission on one thread.

Differences from upstream:

| Change | Switch | Default |
|---|---|---|
| OpenGL calls run on a second thread, at most one frame behind | `debug.ut99.renderthread` (0 off, 1 record on the game thread, 2 threaded) | 2 |
| Vertices and indices stream through a ring buffer | `debug.ut99.noring=1` turns it off, and the render thread with it | on |
| NEON vertex lighting ([notes](docs/port-notes.md#neon-vertex-lighting)) | `debug.ut99.noneon=1` turns it off | on |
| Low-latency 48 kHz audio ([notes](docs/port-notes.md#audio-latency)) | `debug.ut99.audio_rate`, `audio_samples`, `audio_queue` | 48000, 512, 2 |
| Widescreen config and FOV math cached per frame instead of per triangle | none | on |
| armeabi-v7a only, built for Cortex-A15 (`-mcpu=cortex-a15 -mfpu=neon-vfpv4`) | CMake `UT99_SHIELD_K1_TUNE` | ON |
| `clock()`/`unclock()` engine timers compiled out (`stat` timings read 0) | CMake `UT99_DISABLE_CLOCK` | ON |

The `debug.*` switches are Android system properties. Set them with `adb shell setprop <name> <value>` and restart the game; a tablet reboot clears them.

On `DM-Liandri` bot matches, frames over 20 ms fell from 32% to 3.9%. Numbers and open issues: [docs/port-notes.md](docs/port-notes.md).

> [!WARNING]
> The K1-tuned library crashes (illegal instruction) on CPUs without VFPv4/IDIV, such as the OUYA's Cortex-A9. Build with `-DUT99_SHIELD_K1_TUNE=OFF` for those devices.

## Target device

- NVIDIA Shield Tablet / K1, 4x Cortex-A15, 2 GB RAM, 1920x1200, Android 7.0 (API 24)
- OpenGL ES 3.2 driver; this port uses the ES 2.0 renderer
- Facts and benchmark data: [AGENTS.md](AGENTS.md), [docs/k1-reference.md](docs/k1-reference.md)
- Static checks: `python3 tools/k1_lint.py --root .`

## Game data

Provide these folders, extracted or as a ZIP, from your own UT99 v400 install:

```text
System/  Maps/  Textures/  Sounds/  Music/
```

On first launch, choose **Select UT99 folder** or **Select UT99 ZIP**. The app imports the data into its private storage and starts the game.

## Controls

Gamepad is the primary input (Shield controller or any Android pad). Touch controls (RetroTouch) and keyboard are also supported. Default mapping: sticks move/look, triggers fire/alt-fire, shoulders change weapon, A jump, B crouch. Rebind in the in-game controls menu.

## Building

**GitHub Actions** (`.github/workflows/build.yml`) builds the `normal` release APK on every push and PR, signs it with the `ANDROID_KEYSTORE_BASE64` and `ANDROID_KEYSTORE_PASSWORD` repository secrets, and uploads `UT99-Shield-apk` as an artifact. Without the secrets (fork PRs) it uploads an unsigned APK. The first key in the keystore is used and its key password must equal the store password.

**Locally:** Android Studio, with Android SDK, NDK 23.2.8568313 and CMake 3.22.1.

```text
./gradlew buildNormalApk
```

Output is under `app/build/outputs/`. Flavors and tasks: [BUILD-FLAVORS.md](BUILD-FLAVORS.md). Third-party sources (SDL2, ut99dc) are in `third_party/`.

The tuning switches are CMake options. To change them, add e.g. `-DUT99_SHIELD_K1_TUNE=OFF` to `arguments` under `externalNativeBuild.cmake` in `app/build.gradle`.

## Credits

- Andiweli, for the Android port this fork builds on
- The Unreal Engine 1 preservation and porting community (ut99dc, SDL2)

## Legal

Unreal Tournament, Unreal Engine and related names, assets and trademarks are property of Epic Games, Inc. This repository contains no commercial game data. You must own a legal copy of the game. All rights reserved by Epic.
