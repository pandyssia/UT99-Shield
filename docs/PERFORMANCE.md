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

## Measured results

`DM-Liandri` bot matches on the Shield Tablet K1, captured with a temporary in-game profiler (since removed; it is in git history up to commit `dd2f8aa`). Different matches, so treat small differences with caution.

| Build | Average frame | 95th percentile | Frames over 20 ms |
|---|---|---|---|
| Before | 19.0 ms | 25.4 ms | 32% |
| Ring buffer and per-frame config read | 17.3 ms | 21.6 ms | 10% |
| Render thread | 16.9 ms | 19.2 ms | 3.9% |

Open: frames over 33 ms rose from 0.27% to 0.83% with the render thread. Cause unknown.

## Candidate changes (not planned)

1. Cap actor lights per mesh and use stronger mesh LOD.
2. Throttle bot sight checks and path searches.
3. Find the cause of the rare frames over 33 ms with the render thread on.
