tag: shield-v1.1
title: UT99-Shield 1.1
Unreal Tournament for the **NVIDIA Shield Tablet / K1** (Tegra K1, Android 7.0), tuned for smooth play with many bots on screen. A fork of [Andiweli/UT99-Android](https://github.com/Andiweli/UT99-Android).

Unofficial fan port. **No game data included:** you need your own copy of Unreal Tournament v400. Not affiliated with or endorsed by Epic Games. Non-commercial use only.

**Requirements:** a 32-bit ARM CPU with NEON-VFPv4 and integer divide (Cortex-A15 or later). On older CPUs, such as the OUYA's Cortex-A9, it crashes.

**New since 1.0**
- Texture Filtering in the video menu: bilinear, trilinear, anisotropic 2x to 16x.
- S3TC Textures in the video menu, for data that includes them. Off by default.
- Textures and sounds load with the map, to cut stutter in the first minute.
- More audio buffering against occasional skips.
- A touch outside the on-screen controls no longer opens the menu during a match.
- A "UT99 Data" icon imports your game data again, keeping saves and .ini settings.
- Brightness no longer starts at minimum. The non-working "Show Log" menu item is gone.
- Game files of other versions (such as 436) are refused on import. The engine log file is off by default.

**Install**
1. Install `UT99-Shield.apk`. Over 1.0 it updates in place and keeps your data. Coming from upstream UT99-Android, uninstall that first (different signing key); **uninstalling removes its app data, including saves.**
2. On first start, choose your UT99 folder or ZIP (`System`, `Maps`, `Textures`, `Sounds`, `Music`).

**Testing:** the owner reported the new features working on a Shield tablet, using a build of the same code as this APK apart from the version number. They were not measured or checked one by one.
