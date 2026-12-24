# Code review 2026-12-24 (branch shield-k1)

Read-only review. Paths are under `third_party/ut99dc/Source` unless noted. Issues already listed in `docs/port-notes.md` are not repeated.
"Port change" = differs from cbdb054 ("first blood") or later; "original engine" = present in cbdb054.

## NOpenGLESDrv + Core/Inc/UT99Hooks.h

Read fully: NOpenGLESDrv.cpp, NOpenGLESDrvPrivate.h, UT99GLThread.cpp/.h, shader includes, UT99Hooks.h/.cpp. Every GL call is proxied or preceded by `UT99GLAcquire`; frame-slot sync, arena copies, pause/context hand-back and batch bounds looked sound.

### GL-1 [LOW] Renderer Exit() leaks ring buffers, shaders and batch memory
- Location: NOpenGLESDrv/NOpenGLESDrv.cpp:509 (`Exit`), buffers created at :402-405
- Problem: `Exit` frees only `Compose`. Ring VBO/IBO (about 9 MB), shader programs and `VtxData`/`IdxData` are not freed.
- Failure scenario: the renderer is re-created (`ToggleFullscreen` -> `UNSDLClient::TryRenderDevice`) -> old GPU and heap memory stays allocated each time.
- Origin: port change (driver)
- Confidence: medium. Did not check how often Android reaches this path.
- Suggested fix: delete buffers, programs and arrays in `Exit` after `UT99GLAcquire`.

### GL-2 [LOW] ReadPixels returns rows bottom-up, engine screenshot assumes top-down
- Location: NOpenGLESDrv/NOpenGLESDrv.cpp:975
- Problem: raw `glReadPixels` order is returned without flipping.
- Failure scenario: `shot` -> upside-down BMP.
- Origin: original driver
- Confidence: medium. Not run.
- Suggested fix: flip rows after readback.

## NSDLDrv

Read: NSDLClient.cpp fully; NSDLViewport.cpp (about 5800 lines) in large parts, not all (see coverage). Array indices, ProcessEvent parameter structs and IME object liveness checks looked sound.

### NSDL-1 [LOW] Java UI thread writes input globals the game thread reads without sync
- Location: NSDLDrv/Src/NSDLViewport.cpp:1706, :1902, :1993-2010
- Problem: JNI callbacks write plain globals, e.g. `GUT99V101TouchLookX = Clamp(GUT99V101TouchLookX + x, ...)` and the queued-text buffer; `TickInput` copies then resets them.
- Failure scenario: a callback lands between read and reset -> a key press, text or look delta is lost. Writes are bounds-checked, so no overflow.
- Origin: port change (Android port)
- Confidence: medium.
- Suggested fix: mutex/atomics, or post SDL user events.

### NSDL-2 [LOW] Cached touch-down window pointer has no liveness check
- Location: NSDLDrv/Src/NSDLViewport.cpp:2818, used :3044-3131
- Problem: `static UObject* GUT99AndroidTouchDownWindowV169I` is kept until a release handled by the same direct-click path.
- Failure scenario: release handled elsewhere, window garbage-collected, later release reuses the stale pointer -> use-after-free. Contrived sequence; not shown reachable.
- Origin: port change
- Confidence: low.
- Suggested fix: store the object index and validate it, or clear on level change.

## Render/Src

No findings. Read: Shield changes to UnLight.cpp (NEON light batch, compared with the scalar path), UnMeshRn.cpp, UnMeshRnLOD.h, RenderPrivate.h; `URender::Precache` and the memory-stack init in UnRender.cpp. The rest of the UnRender/UnSpan/UnSprite differences from cbdb054 was not reviewed.

## Engine/Src and Engine/Inc

Read the differences from cbdb054: UnTrace, UnGame, UnCanvas, UnChan, UnLevTic, UnLevel, UnScript, UnActor, UnAudio, UnCamera, UnCamMgr, UnDynBsp, UnModel, UnPawn, UnTex, UnEngine, UnActCol, UnPhysic, UnMover, UnFPoly, Inc/*.h. Unchanged original engine code was not reviewed. `PLATFORM_DREAMCAST` branches are not built.

### ENG-1 [MEDIUM] `shot` reads one row past the screenshot buffer
- Status: FIXED in source 2026-12-24; compiles for ARMv7, not run on the device.
- Location: Engine/Src/UnCamera.cpp:709-711
- Problem: the non-MSVC branch is `for( INT i=SizeY; i>0; i-- ) ... Ar->Serialize( &Buf[i*SizeX+j], 3 );` with `Buf` sized `SizeX*SizeY`. The MSVC branch above correctly starts at `SizeY-1`.
- Failure scenario: `shot` (console, or F9 on a keyboard) -> reads `SizeX*4` bytes past the allocation (possible SIGSEGV), writes a garbage row and drops row 0.
- Origin: original engine (cbdb054 UnCamera.cpp:636)
- Confidence: high for the over-read (rechecked in code by the main session); crash likelihood not tested.
- Suggested fix: use the `for( INT i=SizeY-1; i>=0; i-- )` loop on all compilers.

### ENG-2 [LOW] Android BSP node/point limits are half the retail engine's
- Location: Engine/Inc/UnModel.h:25-26; asserted at Render/Src/UnRender.cpp:1941-1942
- Problem: `MAX_NODES = 32768`, `MAX_POINTS = 65536` for Android; cbdb054 had 65536 / 128000. Indices are INT on Android.
- Failure scenario: a large custom map with more than 32768 nodes -> `check()` abort on first render.
- Origin: port change
- Confidence: high that retail maps are safe. Measured all 97 `.unr` files of the local GOTY install: largest is CTF-Darji16 with 15643 nodes and 26483 points. Custom maps not measured.
- Suggested fix: restore 65536 / 128000 for Android.

### ENG-3 [LOW] Native LAN responder answers any sender with a much larger reply
- Location: Engine/Src/UnLevTic.cpp:156-200
- Problem: while hosting, any UDP packet starting with `\` gets a several-hundred-byte server-info reply; the source address is not restricted to the LAN.
- Failure scenario: hosting device reachable from an untrusted network -> usable for small-scale UDP reflection.
- Origin: port change
- Confidence: medium. Stock UE1 query servers behave similarly.
- Suggested fix: reply only to private-range sources.

## Core/Src and Core/Inc

No findings. Read the differences from cbdb054: UnObj.cpp, UnClass.cpp, UnUnix.cpp, UnCorSc.cpp, UnLinker.h, UnMisc.cpp, UnAnsi.cpp, UnName.cpp, UnProp.cpp, UnGUID.cpp, FOutputDeviceAnsiError.h, FOutputDeviceFile.h, UT99LoadProfiler.h, UnFile.h, UnGnuG.h, UnScript.h, UnTemplate.h, UnMath.h, UnMem.h, UnName.h. Not reviewed: UnFilePool.cpp (Dreamcast), UnStaticExports, UnMath.cpp, smaller headers, and unchanged original engine code (package loader input checks included).

## Audio

Read the differences from cbdb054 and the Shield changes: AudioLibrary.cpp, AudioCoreLinux.cpp (Android parts), AudioMixer.cpp (resamplers, mixer loops), AudioSubsystem.cpp, FormatWAV.cpp.

### AUD-1 [MEDIUM] WAV parser trusts chunk sizes; preload runs it on every loaded sound
- Status: FIXED in source 2026-12-24; host-tested (docs/port-notes.md, Audio), not run on the device.
- Location: Audio/Src/FormatWAV.cpp:30-95; `ReadMem`/`SeekMem` in Audio/Src/AudioCoreLinux.cpp; preload at Audio/Src/AudioSubsystem.cpp:226-228
- Problem: `while (FileHeader.Size != 0)` subtracts each chunk size with no bounds check against `MemChunk::DataLength`; `ReadMem` is a plain `memcpy`. A RIFF size that does not match the chunks makes the counter wrap and reading continues past the buffer.
- Failure scenario: a custom map or mod with a truncated or oddly padded WAV -> heap over-read, likely crash at map load (every loaded sound is now parsed, played or not).
- Origin: original engine parser (present in cbdb054); preload is a port change (5e5de77).
- Confidence: high that the bounds check is missing in LoadWAV (rechecked in code by the main session). Did not test a malformed file or survey real community sounds.
- Suggested fix: pass `DataLength` to the reader, stop at the end of the buffer, and skip bad sounds.

### AUD-2 [LOW] Unsupported sound formats are now fatal at map load even if never played
- Status: PARTLY FIXED with AUD-1 (bad rate and non-PCM are muted). Empty data and a missing WAVE header still abort.
- Location: Audio/Src/FormatWAV.cpp:64 and the non-PCM branch; Audio/Src/AudioSubsystem.cpp:226-228, `check(Sound->Data.Num()>0)`
- Problem: `appErrorf` on rates other than 11025/22050/44100, non-PCM data or empty data; `SetViewport` now registers all loaded `USound` objects.
- Failure scenario: custom map containing an unused 8000 Hz or ADPCM sound -> abort at load. (The 48 kHz linear resampler could handle any rate.)
- Origin: checks original; exposure from port change 5e5de77.
- Confidence: medium.
- Suggested fix: log and skip instead of `appErrorf`.

### AUD-3 [LOW] Dangling CurrentMusic after a failed music load
- Location: Audio/Src/AudioSubsystem.cpp:334-348, :642-657
- Problem: a failed `RegisterMusic` leaves `Handle = NULL` with `CurrentMusic` still set. `UnregisterMusic` clears `CurrentMusic` only when `Handle` is non-null, and the pointer is not reported to the garbage collector.
- Failure scenario: module fails in libxmp (or build without libxmp), level changes, the UMusic is collected -> `CurrentMusic->Handle` reads freed memory.
- Origin: port change (music backend).
- Confidence: medium-low. Did not confirm GC collects it on travel.
- Suggested fix: clear `CurrentMusic` in `UnregisterMusic` regardless of `Handle`.

## app/ (Java, manifest, resources, cpp glue, CMake)

Read: MainActivity (startup, launch, all import/extract/activate paths), UT99Paths (data root, validation, ini generation and migration, patch copy), GameActivity (load, lifecycle, input dispatch, Wi-Fi lock, ini writes), parts of Ut99RetroTouchBridge, android_bridge.cpp, AndroidManifest.xml, CMakeLists.txt, app/build.gradle. ZIP path traversal is blocked (canonical-path check). Imports stage and validate before touching the install. Not reviewed: Ut99MouseDiagnostics.java, ChromeOS/Automotive/OUYA paths in detail, `libs/retrotouch.aar`, prebuilt `libxmp.so` (binaries).

### APP-1 [LOW] Rewriting ini files as UTF-8 damages non-UTF-8 bytes
- Location: app/src/main/java/com/ast/ut99/GameActivity.java:775-800, :905-930; app/src/main/java/com/ast/ut99/UT99Paths.java:736-802
- Problem: these paths read and write ini text as UTF-8, while the other ini paths use ISO-8859-1 to preserve legacy CP1251 bytes.
- Failure scenario: a player name or server entry with non-ASCII bytes in AndroidUT99.ini / AndroidUser.ini, then a resolution change or first-run migration -> bytes replaced by U+FFFD.
- Origin: port change
- Confidence: medium. Did not check what encoding the engine writes.
- Suggested fix: use `readBytePreservingText`/`writeBytePreservingText` everywhere.

### APP-2 [LOW] An interrupted ZIP activation does not restore saves
- Location: app/src/main/java/com/ast/ut99/MainActivity.java:1283-1335, :1449-1466
- Problem: the old folder is renamed to a hidden backup, the new one renamed in, then `Save/` and inis are copied back. If the process dies in between, nothing restores them; a backup with no saves (ini settings only) is deleted on the next import.
- Failure scenario: process killed during activation -> game starts without saves; they remain in `.ut99-install-backup-*` for manual recovery.
- Origin: port change
- Confidence: medium-high from reading. The window is short.
- Suggested fix: on startup, restore `Save/` and inis from a leftover backup.

### APP-3 [LOW] Import is not guarded against re-entry
- Location: app/src/main/java/com/ast/ut99/MainActivity.java:79-100, :556-580
- Problem: `onNewIntent` calls `continueStartup()` even while an import thread runs.
- Failure scenario: tap a launcher icon again during an import -> the import screen is replaced; a second import would delete the first one's staging folder.
- Origin: port change
- Confidence: low. Did not verify that Android delivers the intent in this case.
- Suggested fix: keep an "import running" flag and ignore new intents while set.

Note (documented, not a finding): a ZIP re-import replaces the whole data folder except `Save/` and `System/*.ini` (README.md:52), so added maps and mods are removed; the app itself does not warn.

## IpDrv and UWeb

Read: diff against cbdb054 of UdpLink.cpp, TcpNetDriver.cpp, TcpLink.cpp, UnSocket.cpp/.h, IpDrvPrivate.h; TcpLink send/receive/poll paths; the LAN scan in Engine/Src/UnGame.cpp. Not read: InternetLink.cpp (beyond Tick/Destroy), master/update server commandlets, unchanged original code otherwise. UWeb: skipped, no `add_subdirectory`, so not built.

Note: `ATcpLink::execIsConnected` calls `FD_SET(RemoteSocket)` while listening with no client (-1), TcpLink.cpp:154-158. Original code; only a listening TcpLink script reaches it and none was found in the built game (UWeb is not built). Not counted.

### NET-1 [LOW] LAN browser scan sends thousands of datagrams and blocks the game thread
- Location: IpDrv/Src/UdpLink.cpp:310-330 (`AndroidLanRepeatTick`), :187-197 (port range send); Engine/Src/UnGame.cpp `AndroidLanQuickScan`
- Problem: while a UBrowserLocalLink exists, every 3 s it sends to about 256 targets on 31 ports with `sendto` on the game thread (about 7,900 sends). `LANQUERY` first sends about 2,800 datagrams and then waits up to 1.25 s on the game thread.
- Failure scenario: open the LAN server tab with no host present -> UI freeze of 1.25 s or more, ARP/broadcast burst over the /24.
- Origin: port change (upstream)
- Confidence: medium. Did not measure send time or how long the link object lives.
- Suggested fix: broadcast only; make the host sweep a one-off and non-blocking.

### NET-2 [LOW] `ReadText` converts a buffer that is not null-terminated
- Location: IpDrv/Src/UdpLink.cpp:628-646
- Problem: `recvfrom` into `BYTE Buffer[MAXRECVDATASIZE]`, then `appFromAnsi((ANSICHAR*)Buffer)` with no `Buffer[Count]=0` (the `Tick` path does terminate).
- Failure scenario: a script using manual receive mode calls `ReadText` -> stack bytes past the datagram are appended to the string, possibly reading past the buffer.
- Origin: original engine
- Confidence: high from reading; no built script found or searched for that calls it.
- Suggested fix: read `sizeof(Buffer)-1` and terminate at the returned count.

ENG-3 also applies to `AndroidLanNativeBeaconReply` (UdpLink.cpp:249-295), which answers any `REPORT`/`REPORTQUERY` sender.

## Fire, Launch/UnrealTournament, UCC

Read: Fire diff (FractalPrivate.h, UnFractal.cpp) and the spark array resize; Launch.cpp crash handler and `main`/exit. The Fire changes (struct packing, `LOW_MEMORY` spark limits) showed no problem. UCC: skipped, commented out of CMake. `Launch/` (separate desktop launcher): not built.

### LAUNCH-1 [LOW] Crash handler uses functions that are not async-signal-safe
- Location: third_party/ut99dc/Source/UnrealTournament/Src/Launch.cpp:45-132
- Problem: the handler calls `snprintf`, `dladdr`, `_Unwind_Backtrace` and `__android_log_write`.
- Failure scenario: a crash inside the allocator or dynamic loader -> the handler deadlocks and the game hangs instead of exiting.
- Origin: port change
- Confidence: low (uncommon case; not tested).
- Suggested fix: set an `alarm()` or restore the old handlers on entry.

## tools/, docs/k1/tools, CI, Gradle, scripts, SDL2 local changes

No findings. Read: tools/build_umenu.py, .github/workflows/build.yml and release.yml, build.gradle, app/build.gradle, settings.gradle, gradle.properties, .gitignore; `git diff 74b0559 HEAD` of third_party/SDL2 (SDL_androidmouse.c fully, the Java diff partly; these are ChromeOS input paths). Signing secrets are only exposed to the signing step, after the Gradle build; no keystore is tracked. Not read: tools/generate_cyrillic_font_atlas.py, docs/k1/tools/k1_lint.py (developer tools), third_party/ut99dc/scripts/run_dcutil.sh (Dreamcast).

## Skipped

- Not built for Android (no `add_subdirectory` in the Android configuration): AICADrv, KOSDrv, PVRDrv, DCUtil, Editor, OpenGLDrv, SoundDrv, UCC, UnrealEd, UWeb, Launch.
- Vendored SDL2 and prebuilt binaries (libxmp.so, retrotouch.aar).
- UnrealScript sources (IpServer, UBrowser, UMenu, UTMenu and other `Classes/*.uc`, including modified UBrowser ones): not in the review list.

## Second pass: Render/Src

No findings. Read the complete `-w` diff of Render against cbdb054 (560 lines; it contains the upstream/master diff): RenderPrivate.h, UnLight.cpp, UnMeshRn.cpp, UnMeshRnLOD.h, UnRender.cpp, UnSpan.cpp, UnSprite.cpp.

Checked: `LightBatch` against scalar `Light` (lane transposes, specular term, falloff, clamping, scalar tail; it differs only in `Light.W` = 0); 16-byte loads of `Point`/`Normal` stay inside the vertex struct; the `ToLight` arrays are bounded by the unique vertex count and sit under the existing `FMemMark`; the decal `PF_Masked` change uses its own texture cache key in the driver. No new caches or early-outs were added in Render.

## Second pass: Engine box traces (147b5d0)

No findings; the new code is equivalent to the old by reading. `MissesLeafBox` uses the same six planes, offsets (including the 0.1 asymmetry), push-outs, hull-count cap and time span as `CLIP_COLLISION_PRIMITIVE`, and more planes can only narrow the span; it is skipped for owned models, as before. Skipping the recursion matches the only condition under which an empty child did work. The dropped terms in `CONVOLVE_EDGE` are zero, and `Flags` is filled inside the macro, its only reader. Node indices are `INT` on Android, so the casts change nothing.

## Second pass: NSDLDrv (remaining NSDLViewport.cpp ranges)

No new findings. Read lines 1115-1495, 2030-2620, 3225-3300, 3676-3700 and 3900-3975: controller state mirrors and capture bridge, V46/V43/V39/V41 controller routers (array indices are bounded), touch coordinate mapping and direct UWindow touch delivery, key map setup, window creation flags.

## Second pass: app/ (remaining Java and manifests)

Read the remaining ranges of MainActivity, UT99Paths and GameActivity (comments, imports and brace-only lines filtered out), Ut99RetroTouchBridge, Ut99MouseDiagnostics and the automotive manifest. No new findings.

Additions to APP-1 (same problem, more places): `ut99V91SetTouchOverlayFlagInFile` (GameActivity.java:2428-2457) rewrites UMenu.ini/AndroidUser.ini/AndroidUT99.ini/User.ini with the default charset (UTF-8) and drops CR line endings, once, when the touch-overlay migration changes a value; `ensureAndroidControllerFriendlyKeyNames` (UT99Paths.java:659-668) rewrites UMenu.int as UTF-8.

Checked: the V36/V40/V45 ini blocks are appended only when AndroidUT99.ini was just created; `Ut99MouseDiagnostics` showed no caller in MainActivity or GameActivity.

## Second pass: Core leftovers and compat code

No findings. UnMath.cpp: under `PLATFORM_LOW_MEMORY` the tables are not filled, and `UnMath.h` computes `sinf`/`cosf`/`sqrtf` with the same quantisation instead. UnStaticExports.h/.cpp: a linked list built by static constructors. UnFilePool.cpp: read, but only built for Dreamcast. android_glm_compat (column-major multiply and projection matrices) and android_glad_compat (extension checks) are correct by reading.


## Second pass: scripts

No findings. Read tools/generate_cyrillic_font_atlas.py, docs/k1/tools/k1_lint.py and third_party/ut99dc/scripts/run_dcutil.sh (Dreamcast host tool, not part of the Android build).

## Summary (both passes)

| ID | Severity | Location | Title |
|---|---|---|---|
| ENG-1 | MEDIUM | Engine/Src/UnCamera.cpp:709 | `shot` reads one row past the buffer |
| AUD-1 | MEDIUM | Audio/Src/FormatWAV.cpp:30 | WAV parser trusts chunk sizes |
| GL-1 | LOW | NOpenGLESDrv/Src/NOpenGLESDrv.cpp:509 | Exit leaks buffers and shaders |
| GL-2 | LOW | NOpenGLESDrv/Src/NOpenGLESDrv.cpp:975 | ReadPixels is bottom-up |
| NSDL-1 | LOW | NSDLDrv/Src/NSDLViewport.cpp:1706 | JNI input globals unsynchronised |
| NSDL-2 | LOW | NSDLDrv/Src/NSDLViewport.cpp:2818 | Touch-down window pointer not checked |
| ENG-2 | LOW | Engine/Inc/UnModel.h:25 | Lower node/point limits on Android |
| ENG-3 | LOW | Engine/Src/UnLevTic.cpp:156 | LAN responder reflection |
| AUD-2 | LOW | Audio/Src/FormatWAV.cpp:64 | Unsupported format fatal at map load |
| AUD-3 | LOW | Audio/Src/AudioSubsystem.cpp:334 | Dangling music after failed load |
| APP-1 | LOW | GameActivity.java:775 | UTF-8 rewrite of ini files |
| APP-2 | LOW | MainActivity.java:1283 | Interrupted import does not restore saves |
| APP-3 | LOW | MainActivity.java:79 | Import not guarded against re-entry |
| NET-1 | LOW | IpDrv/Src/UdpLink.cpp:310 | LAN scan flood and blocking |
| NET-2 | LOW | IpDrv/Src/UdpLink.cpp:628 | ReadText not null-terminated |
| LAUNCH-1 | LOW | Launch.cpp:45 | Crash handler not signal-safe |

CRITICAL 0, HIGH 0, MEDIUM 2, LOW 14.

## Coverage (both passes)

No build, test or device run; everything comes from reading.

- Read in full or nearly: UT99GLThread.h/.cpp; Render (complete diff against cbdb054); UnTrace.cpp box-trace change; android_bridge.cpp; glad/glm compat; MainActivity, UT99Paths, GameActivity and Ut99RetroTouchBridge/MouseDiagnostics (second-pass ranges with comments and imports filtered out); both manifests; CI workflows, Gradle files and scripts.
- NSDLViewport.cpp: the ranges left after the first pass have now been read. NSDLDrv.h was only searched.
- Read in part: NOpenGLESDrv.cpp; Audio; Core and Engine (changed code only); IpDrv (diff; not InternetLink.cpp as a whole or the master/update server commandlets); Fire and Launch (changed areas); the SDL2 Java diff.
- Not read: most of res/, android/include/xmp.h, smaller Core headers, unchanged original engine code, UnrealScript sources.
