tag: shield-v1.0
title: UT99-Shield 1.0
Unreal Tournament for the **NVIDIA Shield Tablet / K1** (Tegra K1, Android 7.0), tuned for smooth play with many bots on screen. A fork of [Andiweli/UT99-Android](https://github.com/Andiweli/UT99-Android).

Unofficial fan port. **No game data included:** you need your own copy of Unreal Tournament v400. Not affiliated with or endorsed by Epic Games. Non-commercial use only.

**Requirements:** a 32-bit ARM CPU with NEON-VFPv4 and integer divide (Cortex-A15 or later). On older CPUs, such as the OUYA's Cortex-A9, it crashes.

**Changes from upstream**
- OpenGL calls run on a second thread; vertices stream through a ring buffer. On DM-Liandri bot matches, frames over 20 ms fell from 32% to 3.9%.
- NEON vertex lighting.
- Lower audio latency.
- Importing data no longer truncates files when you pick the app's own folder or a copy fails, and reinstalling from ZIP keeps saves and settings.

**Install**
1. Install `UT99-Shield.apk`. It uses the same package name as upstream UT99-Android but a different signing key, so upstream must be uninstalled first. **Uninstalling removes its app data, including saves:** back them up.
2. Start the app and choose your UT99 folder or ZIP (`System`, `Maps`, `Textures`, `Sounds`, `Music`).

**Testing:** this APK was checked on a Shield tablet: upgrade install over 2.3.3, a bot match, three Home/resume cycles and quitting from the menu. The data import changes, controller, sound and long play sessions were not tested on this build.
