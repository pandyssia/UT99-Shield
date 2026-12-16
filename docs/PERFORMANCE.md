# Performance: many bots on the Shield Tablet

Device rules and hardware measurements: `AGENTS.md`, `docs/k1-reference.md`.

## What the lag was

Frame time in busy fights was CPU time on the single game thread. The GPU needed only 6 to 7 ms. Mesh drawing was 8.9 ms of a 20.8 ms busy frame, and most of that was handing triangles to the GL driver one at a time. Vertex lighting, the first suspect, was only about 0.16 ms.

## What fixed most of it

- Streaming vertices through a ring buffer instead of client memory.
- Reading the widescreen config once per frame instead of once per triangle (shipped together with the ring buffer, so their gains are not separated).
- Running GL calls and the buffer swap on a second thread.

## Measured results

`DM-Liandri` bot matches, captured with a temporary in-game profiler (removed since; it is in git history at commit `dd2f8aa`). These were different matches, not a controlled A/B, so treat small differences with caution.

| Build | Average frame | 95th percentile | Frames over 20 ms |
|---|---|---|---|
| Before | 19.0 ms | 25.4 ms | 32% |
| Ring buffer and per-frame config read | 17.3 ms | 21.6 ms | 10% |
| Render thread | 16.9 ms | 19.2 ms | 3.9% |

In busy frames (15 or more meshes) with the render thread, the game thread used 12.2 ms of CPU on average, and 1.6% of them needed more than 16.7 ms. The level tick (scripts and AI) was about 3 ms.

## Open

- The 99th percentile rose from 26.5 to 32.7 ms with the render thread, and frames over 33 ms from 0.27% to 0.83%. Cause unknown; CPU clock scaling is one untested guess.
- The render thread can add up to one frame of input delay.
- The display is not locked at 60 fps in every fight.
