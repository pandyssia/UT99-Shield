# Measuring on this tablet

Entries are `observed` unless tagged.

## 1. Find the limit
Compare GPU time per frame with the CPU time of the busiest thread. The larger one sets the frame rate. If a lower render scale without MSAA shortens the frame, the GPU is the limit. Improving the other side changes nothing visible.

## 2. Test the ceiling before building
A crude switch shows the most an idea could save. If that is little, stop.

| Idea | Ceiling test |
|---|---|
| Cheaper shaders | Replace all of them with texture times vertex color |
| Compressed or smaller textures | Force the smallest mip levels |
| Better draw order, depth pre-pass | Hold the camera still and do not clear depth |
| Value of the current draw order | Make the depth test always pass |
| Less `discard` | Drop the alpha test everywhere |
| Threading or removing a CPU stage | Switch the stage off |

## 3. Compare fairly
- Switch options inside one run, hold the view still, and repeat the first step at the end. Heat changes the clocks between runs.
- For CPU work compare cycles (ms x MHz), not milliseconds. The governor lowers the clock when the load falls, which hides gains.
- Stop background work such as shader preparation first.
- Check that the draw count is unchanged and that there are no shader errors. A shader that fails to compile draws nothing and looks like a speedup.
- Prove with a counter that each switch acted.
- Do not judge a GPU change by the render thread's time. That thread only sees CPU work. Use timer queries, or the frames that reach the screen.
- Compare the picture too, including the mean difference, which shows small brightness shifts.

## 4. Tools on Android 7.0
- **CPU profile:** the 32-bit ARM `simpleperf`, copied into the app's folder and run with `run-as`.
  - First run `adb shell setprop security.perf_harden 0`. It lasts until reboot; set it back to 1 afterwards.
  - Use `-e cpu-clock`. DWARF call chains did not work.
  - It needs an optimized but debuggable build, and the unstripped libraries of that same build.
  - `run-as` fails if the app's data was moved to the SD card.
- **Thread load without a profiler:** read `/proc/<pid>/task/*/stat` twice.
- **Hardware counters (PMU):** at most six events per run (`source-cited`). Whether a non-root profiler can read them is `unverified`. Event list: `k1-reference.md` 2b.
- **GPU time:** `GL_EXT_disjoint_timer_query`. For Vulkan, calibrate the timestamp period (`vulkan.md`).
- **Power:** a PC's USB port may not keep the battery charged under load. Use a wall charger.
- Turn timer queries and periodic logging off in release builds.
