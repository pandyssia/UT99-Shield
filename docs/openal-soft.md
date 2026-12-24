# OpenAL Soft for the K1 sound path

Status: trial on branch `openal-trial`, off by default. Not measured on the tablet yet. Items marked `guess` need measuring.

## Trial build
- `Audio/Src/AudioOpenAL.cpp`; library opened with `dlopen`, original mixer used if it is off or missing.
- `tools/build_openal.sh` builds 1.25.2 with NDK r27 in GitHub Actions (the game stays on r23). `libopenal.so` is not in git.

| Property | Values | Live |
|---|---|---|
| `debug.ut99.openal` | 0 original mixer (default), 1 OpenAL Soft | no |
| `debug.ut99.openal_mode` | 0 speakers, 1 headphones, 2 headphones light (`ambi1`) | 0 and 1 only |
| `debug.ut99.openal_reverb` | 0 off, 1 medium room, 2 large hall, 3 alternates 1 and 2 | yes |
| `debug.ut99.audio_stats` | 1 logs mixer CPU time every 10 s (`logcat -s UT99Audio`), both mixers | yes |

- `UseFilter` selects cubic (`spline`) or linear resampling. Reverb presets are placeholders, not `.eal` data. No occlusion, no per-room reverb, no menu setting yet.

## Verdict
Use **1.25.2**, built with its own newer NDK, as a separate shared library in loopback mode, with the current mixer as fallback. 1.24.3 is the fallback version.

| Version | C++ | Note |
|---|---|---|
| 1.23.1 | 14 | Fallback if 1.24.3 does not build. Lacks the 1.24 fixes for reverb level and EAX rolloff/occlusion filters. |
| 1.24.3 | 17 | Same standard as this project. Uses `std::filesystem`; NDK r23 build not verified. |
| 1.25.2 | 20 | Too new for NDK r23, so built with r27. Fixes possible noise when switching reverbs. |

## Fit
- `alcLoopbackOpenDeviceSOFT` + `alcRenderSamplesSOFT`: we ask for N stereo int16 frames from our mixer thread, then add music and queue to SDL. Low-latency output and libxmp stay as they are. Its own Android backends (OpenSL, Oboe) are not needed.
- Loopback needs explicit attributes: channels, type, frequency.
- Linear distance model with reference 0, max = `Radius`, rolloff 1 gives `1 - d/Radius`, the same fade as now.
- `AL_PITCH` and Doppler built in. Set the speed of sound in Unreal units from `DopplerSpeed` (9000).
- `UseFilter`: choose the per-source resampler (`linear` or `cubic`/`spline`).
- `AL_FILTER_LOWPASS` per source for occlusion.
- `.eal` rooms: feed `AL_EFFECT_EAXREVERB`. Millibels to gain: `10^(mB/2000)`. Copy the mapping from `al/effects/reverb.cpp`, `translate(EAX20LISTENERPROPERTIES)`. The EAX API itself (`ALSOFT_EAX`) defaults to on only for Windows and is not needed.

## Headphone and speaker modes
`ALC_OUTPUT_MODE_SOFT` with `alcResetDeviceSOFT` changes mode at run time. Call it on the mixer thread: a loopback device has no backend thread to stop, so it must not overlap `alcRenderSamplesSOFT`.

| Mode | Value | Effect |
|---|---|---|
| Speakers | `ALC_STEREO_BASIC_SOFT` | Plain panning. From the decoder table, sounds behind are about 3.4 dB quieter than in front. |
| Headphones | `ALC_STEREO_HRTF_SOFT` | Per-sound HRTF: front/back and height. Data set is embedded, 160 KB, 48 kHz, 64 samples. |
| Headphones, light | HRTF plus `hrtf-mode = ambi1` | Cost nearly independent of the number of sounds; more diffuse. Config option, not a device attribute. |

Auto selection: `AudioManager.getDevices` and `AudioDeviceCallback` (API 23) in the launcher code. Offer Auto / Headphones / Speakers, because Bluetooth can be either.

## Cost
- NEON code exists for resampling, mixing and HRTF. It has no fused multiply-add (`vmlaq_f32`).
- HRTF: 32 NEON steps per sample per sound, so 24.6 M steps/s for 16 sounds at 48 kHz. At 2 to 4 cycles each that is 2 to 4.5% of one 2.2 GHz core (`guess`), up to double while directions change.
- Reverb has no NEON intrinsics. During a room change two reverbs run at once. Cost unknown.
- `core/fpu_ctrl.cpp` sets flush-to-zero only for SSE. On ARM, set FPSCR.FZ on the mixer thread to avoid denormals in reverb tails.
- Reference: the current mixer with music uses about 1.7% of a core.

## Build
`ALSOFT_UTILS`, `ALSOFT_EXAMPLES`, `ALSOFT_INSTALL`, `ALSOFT_BACKEND_OPENSL`, `ALSOFT_BACKEND_OBOE` off; `ALSOFT_EMBED_HRTF_DATA`, `ALSOFT_REQUIRE_NEON` on. LGPL v2: keep it a separate `.so`, ship the license text and a link to the source. K1 flavor only at first.

## Trial, in order
1. Build in GitHub Actions.
2. 16 sounds with pitch and Doppler, speaker mode. Measure CPU.
3. Add one reverb. Measure, also during room changes.
4. Headphone mode, full and `ambi1`. Measure.
