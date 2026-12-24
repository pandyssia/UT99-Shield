tag: shield-v1.3
title: UT99-Shield 1.3
Unreal Tournament for the **NVIDIA Shield Tablet / K1** (Tegra K1, Android 7.0), tuned for smooth play with many bots on screen. A fork of [Andiweli/UT99-Android](https://github.com/Andiweli/UT99-Android).

Unofficial fan port. **No game data included:** you need your own copy of Unreal Tournament v400. Not affiliated with or endorsed by Epic Games. Non-commercial use only.

**Requirements:** a 32-bit ARM CPU with NEON-VFPv4 and integer divide (Cortex-A15 or later). On older CPUs, such as the OUYA's Cortex-A9, it crashes.

**New since 1.2**
- Less CPU time spent on collision traces, which helps in fights with many bots.
- The game is compiled as Thumb-2 with link-time optimization, which lowers CPU use.

**Install**
1. Install `UT99-Shield.apk`. Over 1.0, 1.1 or 1.2 it updates in place and keeps your data. Coming from upstream UT99-Android, uninstall that first (different signing key); **uninstalling removes its app data, including saves.**
2. On first start, choose your UT99 folder or ZIP (`System`, `Maps`, `Textures`, `Sounds`, `Music`).
