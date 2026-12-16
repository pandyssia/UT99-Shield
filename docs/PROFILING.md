# In-game performance capture

Instrumentation added in `Core/Src/UT99Perf.cpp` (`UT99Perf.h`). Inactive cost: one flag test per probe. Not yet compiled or run on a device.

## Capture

| Action | How |
|---|---|
| Start | automatic at launch (build option `UT99_PERF_AUTOSTART`). Summary `.txt` is written when the app goes to the background |
| Stop | console `PERF START` / `PERF STOP`, key **F9**, controller **L3+R3 held 1 s**, or **4 fingers held 1 s** on the touchscreen |
| Mark an event | `PERF MARK <text>`, key **F10**, or a quick **L3+R3 tap** while recording |
| Save a snapshot | `PERF SAVE` (stop always saves) |
| Status | `PERF` |

A red line at the top of the screen shows `PERF REC`, elapsed time, frame count and save messages.

## Files

Written to the app's external files folder under `perf/`. Each capture makes two files:

- `perf_YYYYMMDD_HHMMSS.csv`: one row per frame (flushed every 5 s, so a crash loses little)
- `perf_YYYYMMDD_HHMMSS.txt`: summary

```text
adb pull /sdcard/Android/data/com.ast.ut99/files/perf
```

The folder also shows over USB (MTP) under `Android/data/com.ast.ut99/files/perf`. Logcat tag `UT99Perf` echoes start/stop/mark messages.

## CSV columns

| Column | Meaning |
|---|---|
| `t`, `frame_ms` | seconds since start; wall time since the previous frame (includes tick-rate sleep) |
| `tick_ms` | whole `UGameEngine::Tick`; `frame_ms - tick_ms` is the main loop outside it (tick-rate sleep, message pump) |
| `swap_ms` | `SDL_GL_SwapWindow` (vsync wait); `render_ms - swap_ms` is the real render CPU cost |
| `upload_ms`, `uploads` | GL texture uploads |
| `frame_ms`/`faces_ms`/`texlock_ms`/`submit_ms` (LOD meshes) | per-mesh split: vertex transform (`GetFrame`), face/LOD setup, texture locks, triangle submission to the driver (includes driver vertex copy and flushes) |
| `bind_ms` | texture change in the driver: bind lookup, `glBindTexture`, any upload (flush excluded) |
| `shadersw_ms` | shader program switch: `glUseProgram` and attribute setup |
| `setup_ms` | actor light setup (`SetupForActor`) |
| `exec_ms` | render-thread time spent executing GL commands (swap excluded), one frame behind |
| `rtwait_ms` | game thread blocked waiting for the render thread; large means the render thread is the limit |
| `cpu_ms` | game-thread CPU time inside the tick. `tick_ms - cpu_ms` is time spent blocked (vsync, GL driver waits) |
| `gpu_ms` | GPU time for the frame draw (GL timer query), lagged 1-3 frames; absent if the extension is missing |
| `gldraw_ms` | time inside `glDrawElements` (all geometry); part of `render_ms` |
| `light_ms` | mesh vertex lighting batch (normals, lights, fog, projection); part of `mesh_ms` |
| `level_ms` | level tick: actor ticks, script state code, physics, AI |
| `render_ms` | `Client->Tick()`: world draw plus driver |
| `mesh_ms` | time inside `DrawMesh` (actor meshes, including CPU lighting); part of `render_ms` |
| `script_ms` | UnrealScript time (events and state code), inclusive of sight and path time; part of `level_ms` mostly |
| `sight_ms`, `path_ms` | `LineOfSightTo`, `breadthPath*` |
| `meshes`, `tris` | meshes drawn; triangles submitted to the GL driver (all geometry) |
| `draws`, `texbinds`, `shaders` | `glDrawElements` calls, texture binds, program switches |
| `script_events`, `sight_calls`, `path_calls` | call counts |
| `pawns`, `actors`, `map`, `note` | pawn list length, level actor count, map, marks |

Summarize a pulled CSV on the PC: `python tools/perf_summary.py perf_*.csv`.

## Summary file

Duration and average fps; frame time avg/p50/p95/p99/max; share of frames over 33.3 and 50 ms; per-timer avg/p95/max; per-frame counter averages; device GL strings; and **frame time by meshes drawn** (0, 1-2, 3-4, 5-8, 9+). That last table shows directly whether frame time rises with visible NPCs.

## Test procedure

Same map, same spot, same bot skill, 60 s each. Record with 0, 2, 4 and 8 bots, using marks to label phases (`PERF MARK bots=4 combat`). Compare the summaries. Build with `UT99_DISABLE_CLOCK` as you like; the perf capture does not depend on it.

## Reading results

- `level_ms` high, `render_ms` low: AI, script, sight, physics. Look at `script_ms`, `sight_ms`, `path_ms`.
- `render_ms` high: compare `mesh_ms`, `draws`, `texbinds`, `shaders`. `render_ms` minus `mesh_ms` is world geometry and GPU wait.
- `frame_ms` above `level_ms + render_ms`: the tick-rate sleep, input and SDL swap/vsync wait.

## Render thread

GL calls are recorded on the game thread and executed on a `UT99Render` thread, at most one frame behind. `adb shell setprop debug.ut99.renderthread 0` turns it off (1 = record and execute on the game thread, 2 = threaded, default). Restart the game after changing it. It needs the vertex ring buffer, so `debug.ut99.noring=1` also turns it off. With the thread on, `swap_ms` is the render thread's swap time, and `gldraw_ms` / `bind_ms` only measure recording.
