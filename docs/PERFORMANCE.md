# Performance: many NPCs on the Shield Tablet

Status: **hypotheses from code reading. Nothing profiled on a device yet.**
Device rules and measurements: `AGENTS.md`, `docs/k1-reference.md`.

## Why it lags with many bots

The engine (Unreal Engine 1) is single-threaded: one Cortex-A15 core does game logic, bot AI, lighting and draw submission. The other three cores idle. Cost grows with the number of visible bots.

| # | Cost | Where |
|---|---|---|
| 1 | Per-vertex CPU lighting for every visible mesh: normals, `GLightManager->Light()` and `Fog()` per vertex per light, CPU projection. Curved-surface subdivision is forced off (`PF_Flat`). Bot (LOD) meshes take the `DrawLodMesh` path in `UnMeshRnLOD.h`, same lighting idea | `Render/Src/UnMeshRn.cpp` (~480-600), `UnMeshRnLOD.h` |
| 2 | One `DrawGouraudPolygon` per triangle; vertices copied float by float; flush on each texture or shader change (each bot skin) | `NOpenGLESDrv/NOpenGLESDrv.cpp` (`DrawGouraudPolygon`, `SetTexture`, `SetShader`), `NOpenGLESDrvPrivate.h` (`FlushTriangles`) |
| 3 | Bot AI in UnrealScript, line-of-sight checks between pawns (about bots squared), breadth-first pathfinding | `Core/Src/UnCorSc.cpp`, `Engine/Src/UnScript.cpp`, `UnPawn.cpp` (`LineOfSightTo`, `ShowSelf`), `UnRoute.cpp` |
| 4 | `clock()` timers calling `SDL_GetPerformanceCounter` in per-actor and per-triangle code (`STATS=1`); `guard` try/catch wrappers limit inlining | `Core/Inc/UnFile.h`, `UnBuild.h`, `UnUnix.cpp` |
| 5 | Generic 32-bit codegen (no `vfma`, `sdiv`) | `app/src/main/cpp/CMakeLists.txt` |
| 6 | Generated ini enables `HighDetailActors`, `VolumetricLighting`, `Coronas`, dynamic lights | `app/src/main/java/com/ast/ut99/UT99Paths.java` (~1160) |

The adaptive actor-light LOD in `UnRender.cpp` (~538-565) appears to be inside an `#ifdef` that this build may not enable. Verify.

## Done

- K1 compiler flags (`UT99_SHIELD_K1_TUNE`).
- Profiling timers compiled out (`UT99_DISABLE_CLOCK`).

## Measure first

Use the in-game capture ([PROFILING.md](PROFILING.md)); it records the frame breakdown below to CSV.

1. In game: `stat fps`, `stat render`, `stat game` with 1, 4 and 8 bots on the same map and spot. (Timing stats read 0 while `UT99_DISABLE_CLOCK` is ON; use a build with it OFF to profile.)
2. `simpleperf` on the game process; record the top functions.
3. Toggle one ini option at a time: `HighDetailActors`, `VolumetricLighting`, `Coronas`, `NoDynamicLights`.
4. Builds are 32-bit only (armeabi-v7a).
5. Run `tools/k1_lint.py` on every change.

## Candidate changes (in order)

1. Cap actor lights per mesh and use stronger mesh LOD.
2. Batch mesh triangles across textures (texture atlas or fewer flushes); evaluate `UseVAO=True`.
3. Throttle bot sight checks and path searches.
4. Move mesh vertex lighting to NEON, or to a shader.
5. Defaults for Shield: decide on `VolumetricLighting` and `Coronas` from measured gain.

Accept a change only if the 8-bot frame time improves on the device, and record the numbers here with the test conditions.
