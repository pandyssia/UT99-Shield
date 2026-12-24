# UT99-Shield

Unreal Tournament (UT99) for the **NVIDIA Shield Tablet / K1** (Tegra K1, Android 7.0), tuned for smooth play with many bots on screen.

A fork of [Andiweli/UT99-Android](https://github.com/Andiweli/UT99-Android), built on the ut99dc Unreal Engine 1 port and SDL2 / OpenGL ES.

> [!NOTE]
> Unofficial fan port. **No game data included:** you need your own legal copy of Unreal Tournament v400.
> Not affiliated with or endorsed by Epic Games. Non-commercial use only.

## Features added by this fork

### Performance and sound
- OpenGL calls run on a second thread and vertices stream through a ring buffer. On `DM-Liandri` bot matches, frames over 20 ms fell from 32% to 3.9% ([measurements](docs/port-notes.md#performance)).
- NEON vertex lighting.
- Textures and sounds load with the map, so they don't stutter in on first use.
- Low-latency 48 kHz audio.

### Picture and menus
- **Texture Filtering** in the video menu: bilinear, trilinear, or anisotropic 2x, 4x, 8x, 16x.
- **S3TC Textures** in the video menu: use the compressed textures in your data that are higher resolution than the standard ones. Off by default.
- Dithering softens banding in dark gradients.
- The thin lines at skybox corners are gone.
- Brightness starts in the middle instead of at minimum.
- The "Show Log" item, which did nothing on Android, is gone.

### Controls and data
- A touch outside the on-screen controls no longer opens the menu during a match.
- A **UT99 Data** icon imports your game data again, keeping saves and `.ini` settings.
- Imports are safer: they don't truncate files, and newer game files (such as 436) are refused before anything changes.

There are no published downloads: build the APK yourself ([Building](#building)).

## Requirements

- A 32-bit ARM CPU with NEON-VFPv4 and integer divide (Cortex-A15 or later). Older CPUs, such as the OUYA's Cortex-A9, crash unless you build with `UT99_SHIELD_K1_TUNE=OFF`.
- Android 7.0 (API 24) or later.
- Tested on the Shield Tablet (Android 7.0, 1920x1200) only.

## Install

1. Install the APK. It has upstream UT99-Android's package name but a different signing key, so uninstall upstream first. **Uninstalling removes the app's data, including saves:** back them up.
2. Start the app and choose **Select UT99 folder** or **Select UT99 ZIP**.

## Game data

From your own v400 install, side by side in one folder or ZIP:

```text
System/  Maps/  Textures/  Sounds/  Music/
```

- A ZIP import takes only what is inside the game folder it finds, and replaces the whole data folder except `Save/` and `System/*.ini`. Make the ZIP a complete set.
- A folder import merges into the existing data.
- **S3TC textures:** put the `.utx` files that contain them (they ship with the Game of the Year edition) over the standard ones.
- **Extra maps:** add their textures, sounds and any `.u`/`.int` files they need.
- Keep the v400 `Core.u`, `Engine.u`, `Botpack.u` and `Maps/CityIntro.unr`.

To import again later, open **UT99 Data**.

## Controls

Gamepad is the primary input (Shield controller or any Android pad). Touch controls and keyboard are also supported. Default mapping: sticks move and look, triggers fire and alt-fire, shoulders change weapon, A jumps, B crouches. Rebind in the in-game controls menu.

## Switches for testing

Android system properties: `adb shell setprop <name> <value>`, then restart the game. A tablet reboot clears them.

| Property | Default | Effect |
|---|---|---|
| `debug.ut99.log` | 0 | 1 writes the engine log file (critical errors are always written) |
| `debug.ut99.renderthread` | 2 | 0 off, 1 record on the game thread, 2 threaded |
| `debug.ut99.noring` | 0 | 1 turns off the ring buffer and the render thread |
| `debug.ut99.noneon` | 0 | 1 turns off NEON lighting |
| `debug.ut99.dither` | 1 | 0 turns off dithering |
| `debug.ut99.audio_rate`, `audio_samples`, `audio_queue` | 48000, 512, 2 | [Audio tuning](docs/port-notes.md#audio) |

## Building

GitHub Actions (`.github/workflows/build.yml`) builds the release APK on every push and pull request and uploads it as `UT99-Shield-apk`. It signs with the `ANDROID_KEYSTORE_BASE64` and `ANDROID_KEYSTORE_PASSWORD` secrets (first key; key password equals store password); without them the APK is unsigned.

Locally: Android SDK, NDK 27.3.13750724 (r27d) and CMake 3.22.1, then `./gradlew buildNormalApk`. Flavors: [BUILD-FLAVORS.md](BUILD-FLAVORS.md). Build options such as `UT99_SHIELD_K1_TUNE` go in `externalNativeBuild.cmake` in `app/build.gradle`.

## More documentation

- [docs/port-notes.md](docs/port-notes.md): what changed, measurements, open issues
- [AGENTS.md](AGENTS.md): how to work on the code, K1 performance rules
- [docs/k1-reference.md](docs/k1-reference.md): Tegra K1 device data

## Credits

- Andiweli, for the Android port this fork builds on
- The Unreal Engine 1 preservation and porting community (ut99dc, SDL2)

## Legal

Unreal Tournament, Unreal Engine and related names, assets and trademarks are property of Epic Games, Inc. This repository contains no commercial game data. You must own a legal copy of the game.
