# Port notes

What this fork changed, what was measured and what is open. How to work on the repo: `AGENTS.md` section 0.

## Performance

### Cause of the lag with many bots
Busy fights were CPU-bound on the single game thread (GPU 6 to 7 ms). In a 20.8 ms busy frame, mesh drawing was 8.9 ms, mostly submitting one `DrawGouraudPolygon` per triangle. Vertex lighting, the first suspect, was 0.16 ms.

### Fixes
| Fix | Where | Off switch |
|---|---|---|
| GL calls and swap on a `UT99Render` thread, one frame in flight | `NOpenGLESDrv/UT99GLThread.{h,cpp}` | `debug.ut99.renderthread` (0 off, 1 record only, 2 default) |
| Ring VBO/IBO instead of client arrays, orphaned on wrap | `FlushRing` in `NOpenGLESDrv.cpp` | `debug.ut99.noring=1` (also turns the thread off) |
| Widescreen config read once per frame, FOV math cached | `SetSceneNode` | none |

The `UseVAO` ini option is ignored (the old path was broken).

### Measured (`measured`, in game, `DM-Liandri` bot matches)
| Build | Average frame | 95th percentile | Frames over 20 ms |
|---|---|---|---|
| Before | 19.0 ms | 25.4 ms | 32% |
| Ring buffer and config caching | 17.3 ms | 21.6 ms | 10% |
| Render thread | 16.9 ms | 19.2 ms | 3.9% |

- Different matches, not a controlled A/B. Ring buffer and config caching shipped together.
- With the render thread, busy frames (15+ meshes) used 12.2 ms of game-thread CPU; 1.6% needed over 16.7 ms. Level tick (script and AI) was about 3 ms.
- With client arrays, a draw cost about 13 µs and a texture bind 3 to 5 µs.
- The profiler that produced these numbers was removed. Recover it from git history at `dd2f8aa` if you need to measure again.

### Open
- With the render thread, p99 rose from 26.5 to 32.7 ms and frames over 33 ms from 0.27% to 0.83%. Cause unknown (CPU clock scaling is an untested guess).
- Not locked at 60 fps in every fight. The thread can add one frame of input delay.
- Changing resolution with the render thread on is untested.
- The map-load preload has not been measured: no figures for load time, memory or how much stutter it removes.
- Ideas, not planned: cap actor lights, stronger mesh LOD, throttle bot sight checks and pathfinding.

## Audio

### Latency
Cause: a 22,050 Hz stream on a 48,000 Hz device was denied Android's FAST track, plus up to three queued 46 ms buffers.

Fix (`Audio/Src/AudioCoreLinux.cpp`, `AudioMixer.cpp`): 48,000 Hz, 512-sample buffers, two extra buffers queued (one until skips showed up after 1.0), time-critical mixer thread, linear-interpolation resampling. Sounds are resampled when loaded, not at first play in the mixer. The ini `OutputRate` and `Latency` are ignored on Android.

| Property | Default | Range |
|---|---|---|
| `debug.ut99.audio_rate` | 48000 | 22050 restores the old rate |
| `debug.ut99.audio_samples` | 512 | 128 to 2048, power of two; raise if it crackles |
| `debug.ut99.audio_queue` | 2 | 1 to 4 |
| `debug.ut99.log` | 0 | 1 writes the engine log file; crashes are logged either way |

Result: the delay is gone by ear and logcat shows `AUDIO_OUTPUT_FLAG_FAST accepted`. Main menu CPU at 48 kHz: about 1.7% of a core for the mixer (including libxmp music, which follows the output rate), about 4% for all audio threads. Heavy in-fight sound load was not measured.

## NEON vertex lighting
`FLightManager::LightBatch` (`Render/Src/UnLight.cpp`) lights four mesh vertices at a time, for both mesh paths (`UnMeshRnLOD.h` for bots, `UnMeshRn.cpp` for classic meshes). Fog and projection stay scalar, as do unlit meshes and leftover vertices. It matched the scalar result on the device; the speed gain is negligible. Off switch: `debug.ut99.noneon=1`.

## Features added after 1.0

The owner reported the build working on the tablet (`c4af923`); the items were not checked one by one, and nothing here was measured.

| Feature | Where | Notes |
|---|---|---|
| Texture filtering menu (`TextureFiltering`: 0 trilinear, 1 bilinear, 2 to 16 anisotropic) | `UpdateTextureFilter`, video menu | Each anisotropy step costs fill time (`AGENTS.md`). `UseTrilinear` still applies at 0. |
| S3TC menu (`UseS3TC`, off by default) | `UploadTexture`, `UTexture::Lock`, video menu | DXT1 only. A compressed copy is used only if it is larger than the standard one. In a GOTY install most copies are the same size and only lose quality. |
| Preload at map load | `Flush` and `PrecacheTexture` (driver), `SetViewport` (audio) | Uploads on the game thread. |
| No menu on a stray touch in a match | `NSDLViewport.cpp`, finger down | A tap still opens it on the intro flyby. With touch controls off, a tap no longer opens it in a match. |
| Engine log off by default | `Core/Inc/FOutputDeviceFile.h` | `debug.ut99.log`, above. |
| Brightness default 0.5 | `UT99Paths.java` | Also replaces a saved 0. |
| "UT99 Data" launcher icon | manifest alias, `MainActivity.java` | Keeps `Save/` and `System/*.ini`. |
| Version check on import | `UT99Paths.hasWrongVersionPackages` | Refuses non-v400 `Core`, `Engine`, `Botpack` before touching the install. |
| "Show Log" removed | `UMenu.u` | |

Picture fixes (the owner reported that they look good on the Shield tablet; not measured):
- Output dithering in the fragment shader, under half an 8-bit step. `debug.ut99.dither=0` turns it off.
- Skybox corner lines: in sky, mirror and warp frames, `DrawComplexSurface` keeps a surface that holds one texture repetition half a texel inside it.

### Rebuilding `UMenu.u`
The menu changes live in `tools/build_umenu.py`, which exports upstream's scripts, edits and recompiles them. It needs a Windows UT99 install for `UCC.exe`:

```text
python tools/build_umenu.py --install "<UT99 folder>" --work <new folder outside the repo>
```

It compiles with the newer UCC and stamps the package as version 68.
