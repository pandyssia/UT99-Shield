# UT99-Shield

Fork of [Andiweli/UT99-Android](https://github.com/Andiweli/UT99-Android) (remote `upstream`)
tuned for the **NVIDIA Shield Tablet (Tegra K1, Cortex-A15, Android 7.0)**.
Device facts and rules: `AGENTS.md`, `docs/k1-reference.md`, `tools/k1_lint.py`.

## Goal
Stable frame rate with many NPCs/bots on screen. Analysis (code reading, **not yet profiled**):
the game is single-threaded and the cost scales with bots on the CPU:
1. software per-vertex lighting per visible mesh (`Render/Src/UnMeshRn.cpp`)
2. one `DrawGouraudPolygon` per triangle, flush on every texture change (`NOpenGLESDrv`)
3. bot AI in UnrealScript, plus line-of-sight and pathfinding (`UnPawn.cpp`, `UnRoute.cpp`)
4. profiling timers and generic 32-bit codegen

## Done
- `UT99_SHIELD_K1_TUNE` (CMake, default ON): armeabi-v7a built with `-mcpu=cortex-a15 -mfpu=neon-vfpv4`.
  **SIGILL on pre-VFPv4 CPUs (e.g. OUYA).** Use `-DUT99_SHIELD_K1_TUNE=OFF` for a generic build.
- `UT99_DISABLE_CLOCK` (CMake, default ON): `clock()/unclock()` compiled out. `stat` timing overlays read 0.

## Next (measure first with `stat render`, `stat game`, simpleperf)
- Cap actor lights / stronger mesh LOD; try `VolumetricLighting=False`, `Coronas=False`
- Batch mesh triangles across textures, evaluate `UseVAO=True`
- Throttle bot sight checks
- Compare 1/4/8 bot frame times before and after each change

Not yet built or run on a device.

See `README.md`, `ROADMAP.md` and `docs/PERFORMANCE.md` for the current plan.
