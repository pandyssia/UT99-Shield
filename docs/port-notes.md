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

### Build options compared (`measured`, CityIntro flyby, 1.2 sources plus the profiler)
Game-thread hardware cycles per frame (`simpleperf stat`), 2 to 3 runs each.

| Build | Mcycles per frame | vs ARM |
|---|---|---|
| ARM, `-O2` (1.2 release) | 9.8 | |
| Thumb-2 | 9.55 | -2% (within noise) |
| Thumb-2, `-O3` | 9.65 | -1% (within noise) |
| Thumb-2, ThinLTO | 9.2 | -7% |
| Thumb-2, PGO | 9.2 | -6% |
| Thumb-2, ThinLTO and PGO | 9.25 | -6% (not additive) |

- Frame time stayed at the 60 fps cap in all of them. Render-thread cycles did not change (7.5 to 7.6 M).
- `libUnrealTournament.so` with symbols: ARM 11.5 MB, Thumb-2 10.6 MB.
- Since 1.2 the build uses Thumb-2 with ThinLTO (`app/src/main/cpp/CMakeLists.txt`). ARM with LTO was not tested.
- 11-bot `DM-Liandri` matches vary too much between runs to compare builds.
- ARM build, 11 bots: game thread 12.7 ms CPU in a busy run, GPU 9.9 ms. In a CPU sample of that scene, BSP box traces (`FBoxLineCheckInfo::BoxLineCheck`, `SetupHulls`, `ClipTo` in `Engine/Src/UnTrace.cpp`) were about 1/5 of game-thread samples.

### BSP box traces (`measured`)

`Engine/Src/UnTrace.cpp`:
- Level leaves are rejected by their bounding box before the hull planes are transformed (`MissesLeafBox`). In 11-bot `DM-Liandri` this rejects 99% of the solid leaves reached.
- Empty children with no solid hull are not recursed into; the edge convolution skips its zero terms; hull flags are computed only when edges are clipped; box push-out uses `fabsf`.

Old and new code timed on the same traces, in turns (branch `k1-profile`, variant `thumb-lto-verify`, `UT99_BOX_VERIFY`):
- Line box traces take 36 to 37% less time (about 64 to 41 us per trace), in each of 4 matches.
- Estimate from the totals: 3 to 4% of game-thread time in these matches.
- No mismatch against the old code in any trace of the intro and 8 bot matches.
- `simpleperf` sampling of separate matches could not resolve the difference (box symbols 12.8% old, 12.3% new): match to match variation is larger.


### Profiling again
Branch `k1-profile` (not for merge; deleted 2026-12-24, last commit `d0aca5f`, kept outside git: `git fetch dist/k1-profile.bundle k1-profile:k1-profile`): the profiler restored, CI variants (`.github/workflows/profile.yml`), and `debug.ut99.map` to start in any map in debuggable builds. Use the `simpleperf` from NDK r16b; r21 and r23 die with SIGILL on this tablet.

### Open
- With the render thread, p99 rose from 26.5 to 32.7 ms and frames over 33 ms from 0.27% to 0.83%. Cause unknown (CPU clock scaling is an untested guess).
- Not locked at 60 fps in every fight. The thread can add one frame of input delay.
- Changing resolution with the render thread on is untested.
- The map-load preload has not been measured: no figures for load time, memory or how much stutter it removes.
- Ideas, not planned: cap actor lights, stronger mesh LOD, throttle bot sight checks and pathfinding.

## Compiler
NDK r27d (Clang 18) since 2026-12-24, r23 before. Needed `ALooper_pollOnce` in SDL's `SDL_androidsensor.c` (`ALooper_pollAll` was removed) and minSdk 24 (r27 supports 21 and up). Speed is the same (`measured`, CityIntro, two runs each): game thread 42.1 to 43.1% of a core with r23, 42.3 to 42.6% with r27; render thread 31 to 32% with both.

Open: `ensureAndroidBrightness` (`UT99Paths.java`) appends another `Brightness=0.5` block to `AndroidUT99.ini` at every start, although the key is there. `String.matches` appears to return false on the tablet; cause not found. It may undo a brightness set in the menu (not tested).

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

WAV loading (`Audio/Src/FormatWAV.cpp`): every read is bounded by the buffer. A malformed WAV, non-PCM data, or a rate other than 11025/22050/44100 Hz is logged and replaced by one silent sample instead of aborting the map load. Host test: same output as the old parser on 1662 retail sounds; 200,000 mutated files with no over-read under AddressSanitizer. Not tested on the device. Still fatal: empty sound data and data without a WAVE header (`RegisterSound`).

### Missing versus the Windows driver (source reading, not measured)

The Windows game uses `Galaxy.dll`; its source is not in this tree. The port uses Epic's simpler `GenericAudioSubsystem`. The gaps below are in the original ut99dc source (`git show 50495b2:third_party/ut99dc-master.zip`) too, not caused by this port. They apply to the original mixer; the OpenAL mixer (`docs/openal-soft.md`) adds pitch, Doppler, reverb and muffling.

| Feature | State here |
|---|---|
| Pitch and Doppler | Computed in `AudioSubsystem.cpp`; `StartSample` and `UpdateSample` ignore `Freq`. The Android ini template sets no `DopplerSpeed` (Windows: 9000); set it before enabling Doppler. |
| Zone reverb | Not implemented. The engine still has the `ZoneInfo` data (`bReverbZone`, `MasterGain`, `CutoffHz`, `Delay[6]`). |
| Surround | `UseSurround` sets `AUDIO_SURPAN`, which the mixer does not handle: left inverted, right about 3x. Keep it off. |
| Music fades | `MusicFade` stays 1.0 and `Transition` is not acted on; songs cut. |
| A3D/EAX | `RenderAudioGeometry` is empty. |
| `UseFilter` | Sets `AUDIO_COSINE`, which nothing reads. |

### Reverb data available (`measured` from the files, nothing played)

- Only 9 of the 97 stock maps have `bReverbZone` zones (30 zones): AS-Frigate, CTF-EpicBoy, CTF-EternalCave, CTF-HallOfGiants, CTF-November, DM-Peak, DM-Stalwart, DM-StalwartXL, DOM-Sesmar.
- Creative's EAX update (`Windows UT99 Install/EAX updates`, local, not in git, do not redistribute) has a patched `Galaxy.dll` (built from v436 paths), `EaxMan.dll` and 33 `.eal` files (9 CTF, 24 DM). Together with the zones above: 37 maps.
- Unpack: 7-Zip on the `.exe`, then `tools/is5_extract.py data1.hdr data1.cab <out>`.

`Reverb.txt` (`assets/ut99_patches/System`, copied to `System/` after an install) holds the rooms of 32 of those maps in our own format: numbers only, no Creative files. Made by `python tools/build_reverb.py <eal dir> <Maps dir>`, read by `AudioReverb.cpp`; DM-Morbias][ is missing because Creative's file is cut short.
- `map <name>`; `room <12 numbers>` in the order of `ALReverbRoom`; `cells <x y z size>`, then one line with an octree: `+` is followed by its 8 parts, a letter is a room, `-` no reverb, `.` solid. Smallest cell 16 units.
- `measured`: 25891 of 26155 actors (99.0%) get the room of the `.eal` data; the rest are within 16 units of a room boundary.
- Map versions (`measured`, MD5): the 32 maps are identical in the GOTY install and on the tablet. Of the 97 GOTY maps only `CityIntro` and `UTCredits` differ (GOTY package version 69, tablet 68: keep the tablet ones).
- Maps not in the file use their `bReverbZone` zones (conversion is a `guess`, `ZoneRoom`).
- Tried and dropped: one room per Unreal zone (71% agreement), nearest path point (90%).

`.eal` is RIFF. `envp`: room names (32 bytes each) and `lisp`, 56 bytes per room, matching the EAX 2.0 listener struct (room, roomHF, rolloff, decay time, decay HF ratio, reflections, reflections delay, reverb, reverb delay, environment, size, diffusion, air absorption, flags). `matp`: occlusion/obstruction materials, 16 bytes.
`gemp`/`gema`, 32-bit values:

| Part | Size |
|---|---|
| Header: extra records E, zones Z, ?, nodes N, leaves L | 5 |
| Extra records (only CTF-LavaGiant) | 4*E |
| Room per zone (-1: none); zone 0 is the outside | Z |
| Unknown tables, probably zone-to-zone materials | 1+Z*(Z+3) |
| BSP nodes: point 3f, normal 3f, front, back, parent, 2 unknown; child high bit set = leaf | 11*N |
| Leaves: ?, zone (-1: solid) | 2*L |
| Box count, then boxes: material, min 3f, max 3f | 1+7*B |

Position is (X, Z, -Y) of the Unreal location. Checked against the maps: 69 of 70 path points in water zones get an underwater room, 6 dry ones do.

## NEON vertex lighting
`FLightManager::LightBatch` (`Render/Src/UnLight.cpp`) lights four mesh vertices at a time, for both mesh paths (`UnMeshRnLOD.h` for bots, `UnMeshRn.cpp` for classic meshes). Fog and projection stay scalar, as do unlit meshes and leftover vertices. It matched the scalar result on the device; the speed gain is negligible. Off switch: `debug.ut99.noneon=1`.

## Features added after 1.0

The owner reported the build working on the tablet (`c4af923`); the items were not checked one by one, and nothing here was measured.

| Feature | Where | Notes |
|---|---|---|
| Texture filtering menu (`TextureFiltering`: 0 trilinear, 1 bilinear, 2 to 16 anisotropic) | `UpdateTextureFilter`, video menu | Each anisotropy step costs fill time (`docs/k1/docs/rendering.md`). `UseTrilinear` still applies at 0. |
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
