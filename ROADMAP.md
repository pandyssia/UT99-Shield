# Roadmap (UT99-Shield)

Priority is a stable frame rate with many bots on the Shield Tablet (K1). The work is paused here as good enough.

## Done
- [x] K1 compiler flags, armeabi-v7a only
- [x] Engine `clock()` timers compiled out
- [x] GitHub Actions build with APK signing
- [x] Audio latency fix (48 kHz low-latency path)
- [x] NEON vertex lighting (small gain)
- [x] Per-frame config and FOV caching in the renderer
- [x] Vertex ring buffer
- [x] Render thread for GL submission
- [x] Measured on the device, then removed the profiler

## Possible later work
- [ ] Find the cause of the rare frames over 33 ms with the render thread on
- [ ] Cap actor lights, stronger mesh LOD
- [ ] Throttle bot sight checks and pathfinding (level tick is about 3 ms)

## Not planned
- Denver-based K1 devices
- 64-bit (arm64-v8a) builds
- New gameplay features unrelated to performance
