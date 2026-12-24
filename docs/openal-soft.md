# OpenAL Soft for the K1 sound path

Status: branch `openal-trial`, on by default there, set in the menu. Runs on the tablet; sound not judged by ear yet. Items marked `guess` need measuring.

## How it is wired
- `Audio/Src/AudioOpenAL.cpp`: the mixer. Library opened with `dlopen`; the original mixer is used if it is off or missing.
- `Audio/Src/AudioReverb.cpp`: which room the listener is in. `AudioSubsystem.cpp`: `ApplyOptions`, `SwitchMixer`, `UpdateRoom`, `SoundMuffle`.
- `tools/build_openal.sh` builds 1.25.2 with NDK r27 plus `tools/openal-hrtf-mode.patch` (the game stays on r23). `libopenal.so` is not in git. The patch exports `ut99SetHrtfAmbi1`: `hrtf-mode` is otherwise read from the config file only once.

Menu: Options, Preferences, Audio (`audio_window` in `tools/build_umenu.py`). Saved under `[Audio.GenericAudioSubsystem]`. Everything applies while playing, also with the menu open.

| Setting | Key | Values (default first) |
|---|---|---|
| 3D Sound | `UseOpenAL` | True, False |
| Sound Output | `SoundOutput` | 0 auto, 1 speakers, 2 headphones (`ambi1`), 3 headphones HQ (full HRTF) |
| Reverb | `ReverbMode` | 1 map rooms, 0 off, 2 always (standard room where none is known) |
| Reverb Strength | `ReverbVolume` | 128 as authored; 0 to 255, 0 turns reverb off |
| Muffle Through Walls | `UseOcclusion` | True, False |

- Auto: wired headphones or Bluetooth give 2, all else (tablet, HDMI, dock, USB) gives 1. `GameActivity.updateAudioRoute`. Not tested with real headphones or HDMI. If headphones and HDMI are both connected, it picks headphones.
- Changing mixer reloads all sounds: about 0.03 s to OpenAL, 2.8 s to the original (it resamples everything to 48 kHz) (`measured`, 372 sounds).
- Muffling: `FastLineCheck` from listener to sound, each sound every 4th frame. Level geometry only, not doors or lifts. Full: gain 0.6, treble 0.15 of that; half if a point 48 units higher is in sight. Values are `guess`.
- Native bool properties: neighbours in `StaticConstructor` get successive bit masks, so a C++ default of 1 is wrong for the second. Keep another type between them.

Test overrides, live, empty = menu value: `debug.ut99.openal` 0/1, `openal_mode` 0 speakers/1 light/2 full, `openal_reverb` 0/1/2, `openal_occlusion` 0/1. `debug.ut99.audio_stats` 1 logs CPU time every 10 s (`logcat -s UT99Audio`), both mixers.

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
- `AL_FILTER_LOWPASS` per source for muffling.
- Rooms: `AL_EFFECT_EAXREVERB`. Millibels to gain: `10^(mB/2000)`. Copy the mapping from `al/effects/reverb.cpp`, `translate(EAX20LISTENERPROPERTIES)`. The EAX API itself (`ALSOFT_EAX`) defaults to on only for Windows and is not needed.

## Headphone and speaker modes
`ALC_OUTPUT_MODE_SOFT` with `alcResetDeviceSOFT` changes mode at run time. Call it on the mixer thread: a loopback device has no backend thread to stop, so it must not overlap `alcRenderSamplesSOFT`.

| Mode | Value | Effect |
|---|---|---|
| Speakers | `ALC_STEREO_BASIC_SOFT` | Plain panning. From the decoder table, sounds behind are about 3.4 dB quieter than in front. |
| Headphones | `ALC_STEREO_HRTF_SOFT` | Per-sound HRTF: front/back and height. Data set is embedded, 160 KB, 48 kHz, 64 samples. |
| Headphones, light | HRTF plus `hrtf-mode = ambi1` | Cost nearly independent of the number of sounds; more diffuse. Config option, not a device attribute. |

Auto selection: `AudioManager.getDevices` and `AudioDeviceCallback` (API 23) in the launcher code. Offer Auto / Headphones / Speakers, because Bluetooth can be either.

## Cost (`measured`)
DM-Liandri, 15 bots, 7 to 16 voices, 48 kHz, 512-frame blocks, `UseFilter=True` (cubic). Thread CPU time as a share of one core at its current clock (sampled 1.2 to 2.1 GHz; clocks differ between runs, so compare roughly). 10 s windows, `debug.ut99.audio_stats`.

| Effects mixer | Average | Peak block |
|---|---|---|
| Original | 1.0 to 1.5% | 3% |
| OpenAL, speakers | 5.3 to 5.8% | 10% |
| + reverb | 10% | 15% (45% once, when it was turned on) |
| + reverb changing every 2 s | 12% | 18% |
| Headphones light (`ambi1`), no reverb | 10% | 16% |
| Headphones full HRTF, no reverb | 25% | 33% |
| Headphones full HRTF, changing reverb | 29 to 33% | 57% |

- With the menu defaults (map reverb and muffling on, speakers): 8 to 12% average, 18% peak (DM-Liandri, DM-Deck16][).
- Switching speakers to headphones live costs one block of about 4 times real time (411%): likely an audible gap.
- Music adds 0.9 to 1.5% either way. The effect on frame rate is not measured.
- An earlier paper estimate for full HRTF (2 to 4.5%) was far too low.
- Not tried yet: `hrtf-size = 32`, linear resampling, STL hardening off (`ALSOFT_STL_HARDENING=None`), flush-to-zero comparison.

## Build
`ALSOFT_UTILS`, `ALSOFT_EXAMPLES`, `ALSOFT_INSTALL`, `ALSOFT_BACKEND_OPENSL`, `ALSOFT_BACKEND_OBOE` off; `ALSOFT_EMBED_HRTF_DATA`, `ALSOFT_REQUIRE_NEON` on. LGPL v2: keep it a separate `.so`, ship the license text and a link to the source. K1 flavor only at first.
