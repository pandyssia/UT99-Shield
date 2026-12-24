# CPU, threads, audio, memory and build

Format of each entry: **what to do.** Why. Exceptions. `evidence`. Entries are `measured` unless tagged. Full numbers: `k1-reference.md` 2b, and 2c phase 1.

## Data layout and memory access
- **Size hot data for a 32 KB, 2-way L1 cache with 64-byte lines.** Start with loop tiling and interchange. Compare L1D and L2 refill counts before and after. `source-cited`
- **Keep fields that a hot loop uses in the same 64-byte line, and split out rare ones.** `source-cited`
- **Shift buffers that are read in lockstep by 64 bytes each.** Buffers with the same offset within a 4 KB page compete for 4 L1 sets (8 lines). A 16 KB stride is not specially bad.
- **Avoid touching many 4 KB pages per iteration.** The L1 data TLBs cover 128 KB each, the L2 TLB 2 MB (arithmetic). Do not assume huge pages. `unverified`
- **Remove a copy or shrink the data before tuning a copy loop.** Hand-written NEON copies into mapped GPU memory were no faster than `memcpy`. `observed`
- **Do not cache results by hashing large inputs.** Memory reads are slow, so the check can cost as much as the work. Use explicit dirty flags. `observed`
- **Remember that CPU and GPU share memory bandwidth.** Test CPU work with and without GPU load.

## Threads
- **Use at most four busy threads, counting game, render and audio.** Compute scaled 3.99x on 4 threads and not beyond. The low-power companion core never runs beside the main four (`source-cited`); a cluster switch may cause a frame spike.
- **Use at most two threads for memory-bound work.** Reads reached about 4.5 GB/s with 2 threads and no more with 4; `memcpy` got slightly slower.
- **Give each thread's counters, queues and locks their own 64-byte line.** Atomics on a shared line were 8.9x slower with 4 threads. STREX failures (PMU event 0x6E) point at contention.
- **Check how long idle workers spin before they sleep.** `observed`
- **Use `Process.setThreadPriority`, not hard CPU affinity.** Affinity breaks load balancing. `source-cited`

## Frame loop
- **Cap the frame rate on purpose and state the budget:** 16.7 ms at 60 or 33.3 ms at 30. Keep vsync on. The panel has one mode, 60 Hz (`observed`).
- **Do not plan with 2.2 GHz.** Under a periodic 60 Hz load the CPU ran at mostly 1.2 to 1.5 GHz, so 14 ms of work took 23.8 ms.
- **For pacing, use `EGL_ANDROID_presentation_time`.** It is present; `EGL_ANDROID_get_frame_timestamps` is not. `observed`
- **Do not allocate managed objects per frame.** Keep the loop native and pooled. `knowledge`
- **Avoid Android views on top of the game surface** (touch controls, overlays). They keep the UI `RenderThread` busy. `observed`
- **Load assets off the render and UI threads.** `knowledge`

## Audio
- **Call `setPositionNotificationPeriod` with any finite period on a write-mode `AudioTrack` in a 32-bit app.** No listener is needed. Without it, Android 7.0's callback thread can use a whole core, because an infinite wait overflows a 32-bit `time_t`. Look for a busy thread named `AudioTrack`. `observed`, cause read in AOSP

## Memory
- **Tie budgets to `ActivityManager.getMemoryClass()`, and implement `onTrimMemory`.** On Vulkan also use the heap size, about 1.28 GiB. `knowledge`
- **Count GPU memory as system RAM.** Android killed the app at a 384 MB allocation. `glBufferData` commits only on first use, so the cost shows up later.

## Build
- **Target `armeabi-v7a` with `-mfloat-abi=softfp`.** Never `hard`. `knowledge`
- **For a K1-only build add both `-mcpu=cortex-a15` and `-mfpu=neon-vfpv4`.** The first gives `sdiv` (7.7x on integer division), the second `vfma` (14 to 29% on float loops). Check the disassembly for both. That code crashes on devices without them, so keep it in its own variant or choose the library at runtime.
- **Enable VFPv4 if the code calls `fmaf` or `fma`.** Otherwise each call runs a slow software routine. The result is the same, even with `-ffp-contract=off`. `observed`
- **Use NEON for float loops.** 3 to 5x faster than scalar code. For other devices, detect it at runtime (NDK `cpufeatures` or `/proc/cpuinfo`) and keep a scalar fallback. Profile first: if most samples stand on loads and stores, the code waits for memory and NEON will not help. `observed`
- **Help the auto-vectorizer** with `__restrict` and trip counts in multiples of four or eight, and read its report. `knowledge`
- **Compare `-O2`, `-O3` and `-Os` for CPU-bound modules.** Inlining and unrolling can inflate hot code. Use `__builtin_expect` only with branch-mispredict data. `source-cited`
- **Do not propose Thumb-2 as a gain with `ndk-build` or CMake.** It is already the default there. `knowledge`
  - Exception: if you call the NDK's `clang` directly, pass `-mthumb`. It builds ARM code otherwise (checked with NDK r27d). A large program was smaller and faster as Thumb-2. `observed`
- **Try a profile-guided build for large, branchy CPU code.** It was clearly faster than plain `-O2`. Build with `-fprofile-generate`, run typical work on the tablet, merge with `llvm-profdata`, rebuild with `-fprofile-use`. Record again after big code changes. `observed`
- **Do not use VFP vector mode.** The A15 does not support it. `source-cited`
- **Do not rewrite loops everywhere to count down or use 32-bit counters.** Only inside a profiled hot loop. `estimate`

### Audio and helper processors
- **Do not plan on the audio coprocessor (AVP with its Vector Coprocessor).** The datasheet (DS-06742-007v02, 1.2.6.1) lists resampling, reverb, FFT and 3D audio for it, but the installed firmware does not offer them. Checked with root, read-only, stock Android 7.0:
  - `/dev/tegra_avpchannel` is `media:drmrpc 0660`, `/dev/tegra_audio_avpchannel` is `media:media 0660`: closed to apps. `observed`
  - `/vendor/firmware/nvavp_*` is an OS, one audio program (12.8 KB), MP3 and AAC decoders and video decoders. No reverb, HRTF or filter program. `observed`
  - The kernel interface (`include/linux/tegra_avp_audio.h`) has two PCM and two decode streams with a volume each; no pitch, position or effects. `source-cited`
  - Nothing had it open and its `vcp` clock was off (game not running). `observed`
  - Our effects would need new firmware for a unit with no public toolchain found. `estimate`
- What reaches it is probably `MediaCodec` `OMX.Nvidia.{mp3,mp2,wma,eaacp}.decoder` (`estimate`). It does not help tracker music or effect mixing.
- Audio hub mixers (DAM) are behind `/dev/snd` (`system:audio 0660`), closed to apps. Platform effects (`audio_effects.conf`) list only the stock Android bundle and reverb libraries, which run on the CPU. `observed`
- VIC (2D scaling, blending), video encode/decode and ISP do nothing for game code. `knowledge`

## CUDA
- **A CUDA runtime is on the stock Android 7.0 image:** `libcuda.so`, driver 8000, compute 3.2; `cuInit` and `cuCtxCreate` succeed from `adb shell`. It is in `public.libraries.txt`, so apps should be able to load it. `observed` (inside an app: `unverified`)
- **Do not use it for audio or small per-frame jobs.** It shares the one GPU with rendering, and a result needs a round trip. `estimate`
- **Do not use `__ldg`.** It is documented for compute capability 3.5; this GPU is 3.2. Check the generated SASS before using `-Xptxas -dlcm=cg`. `source-cited`
- **Watch occupancy and register pressure.** There is only one SMX. Read limits from the device. Add bank-conflict padding only with profiler evidence. `knowledge`
