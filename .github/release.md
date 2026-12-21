tag: shield-v1.2
title: UT99-Shield 1.2
Unreal Tournament for the **NVIDIA Shield Tablet / K1** (Tegra K1, Android 7.0), tuned for smooth play with many bots on screen. A fork of [Andiweli/UT99-Android](https://github.com/Andiweli/UT99-Android).

Unofficial fan port. **No game data included:** you need your own copy of Unreal Tournament v400. Not affiliated with or endorsed by Epic Games. Non-commercial use only.

**Requirements:** a 32-bit ARM CPU with NEON-VFPv4 and integer divide (Cortex-A15 or later). On older CPUs, such as the OUYA's Cortex-A9, it crashes.

**New since 1.1**
- The thin vertical lines at skybox corners are gone.
- Dithering softens banding in dark gradients.
- S3TC Textures now uses a compressed texture only where it is higher resolution than the standard one. Same-size copies only added blocky artifacts.

**Install**
1. Install `UT99-Shield.apk`. Over 1.0 or 1.1 it updates in place and keeps your data. Coming from upstream UT99-Android, uninstall that first (different signing key); **uninstalling removes its app data, including saves.**
2. On first start, choose your UT99 folder or ZIP (`System`, `Maps`, `Textures`, `Sounds`, `Music`).

**Testing:** the owner reported that these changes look great on a Shield tablet, using a build of the same code as this APK apart from the version number. They were not measured or checked one by one.
