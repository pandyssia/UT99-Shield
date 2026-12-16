# Roadmap (UT99-Shield)

Priority is a stable frame rate with many bots on the Shield Tablet (K1). Details: [docs/PERFORMANCE.md](docs/PERFORMANCE.md).

## Done
- [x] Fork from Andiweli/UT99-Android; remotes `origin` (this repo) and `upstream`
- [x] K1 compiler flags for armeabi-v7a (`UT99_SHIELD_K1_TUNE`)
- [x] Profiling timers compiled out (`UT99_DISABLE_CLOCK`)
- [x] Optimization guide and device data (`AGENTS.md`, `docs/k1-reference.md`, `tools/k1_lint.py`)

- [x] Vertex ring buffer and render thread for GL submission, 32-bit only builds

## Next
- [ ] Build and run on the Shield; confirm the build works
- [ ] Baseline: fps with 1, 4 and 8 bots (`stat fps`, simpleperf)
- [ ] Ini toggles: `HighDetailActors`, `VolumetricLighting`, `Coronas`, dynamic lights
- [ ] Cap actor lights, mesh LOD
- [ ] Fewer draw flushes for mesh rendering; `UseVAO` test
- [ ] Throttle bot sight checks / pathfinding
- [ ] NEON or shader vertex lighting

## Not planned
- Denver-based K1 devices
- 64-bit (arm64-v8a) builds; this fork ships armeabi-v7a only
- New gameplay features unrelated to performance
