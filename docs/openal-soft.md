# OpenAL Soft for the K1 sound path

Status: on `master`, on by default, set in the menu. Played on headphones once; the changes made after that (own-sound placement, 32-sample headphones, muffling, crossfeed) are not judged by ear yet. Items marked `guess` need measuring.

## How it is wired
- `Audio/Src/AudioOpenAL.cpp`: the mixer. Library opened with `dlopen`; the original mixer is used if it is off or missing.
- `Audio/Src/AudioReverb.cpp`: which room the listener is in. `AudioSubsystem.cpp`: `ApplyOptions`, `SwitchMixer`, `UpdateRoom`, `SoundMuffle`.
- `tools/build_openal.sh` builds 1.25.2 with NDK r27 plus `tools/openal-hrtf-mode.patch`. `libopenal.so` is not in git. The patch exports `ut99SetHrtf(order, size)`, applied by the next device reset: order 0 = every sound filtered on its own, 1 to 3 = ambisonic order; size = filter length, 0 = all 64 samples. Both are otherwise read from the config file only once.
- Locks: the mixer thread renders under `RenderLock` only (against destroying or resetting the context). The game thread holds the audio lock (`ALock`) while it updates sounds; the mixer takes it only for the original mixer. Music has its own `MusicMutex`. Never hold `ALock` while rendering.
- Finished voices are found on the game thread, in `ALBeginUpdates`.

Menu: Options, Preferences, Audio (`audio_window` in `tools/build_umenu.py`). Saved under `[Audio.GenericAudioSubsystem]`. Everything applies while playing, also with the menu open.

| Setting | Key | Values (default first) |
|---|---|---|
| 3D Sound | `UseOpenAL` | True, False |
| Sound Output | `SoundOutput` | 0 auto, 1 speakers, 2 headphones (32-sample HRTF), 3 headphones HQ (64) |
| Reverb | `ReverbMode` | 1 map rooms, 0 off, 2 always (standard room where none is known) |
| Reverb Strength | `ReverbVolume` | 128 as authored; 0 to 255, 0 turns reverb off |
| Muffle Through Walls | `UseOcclusion` | True, False |

- Auto: wired headphones or Bluetooth give 2, all else (tablet, HDMI, dock, USB) gives 1. `GameActivity.updateAudioRoute`. Not tested with real headphones or HDMI. If headphones and HDMI are both connected, it picks headphones.
- Changing mixer reloads all sounds: about 0.03 s to OpenAL, 2.8 s to the original (it resamples everything to 48 kHz) (`measured`, 372 sounds).
- Muffling: `FastLineCheck` from listener to sound, each sound every 8th frame, fading at 3 per second. Level geometry only, not doors or lifts. Three more points (48 up, 64 to each side) each take off a quarter if in sight. Full: direct sound gain 0.7 and treble 0.3 of that; reverb send 0.85 and 0.65. Values are `guess`; the first ones (0.6 / 0.15, echo muffled as much, 8 per second) cut weapons off too abruptly.
- The listener's own sounds (`PlaceOwnSound`), first person only: weapon at the hand (`Handedness`), footsteps below, voice and announcer ahead. At their real position, inside the body, headphones gave no clear direction.
- Close sounds spread over 0.1 of their radius; at most 96 units on headphones, none for own sounds.
- Music crossfeed (`CrossfeedMusic`): Bauer, 700 Hz, 6 dB, only with OpenAL on a headphone output.
- Effects plus music are bent smoothly above 3/4 of full scale (`SoftClip`) instead of cut off.
- Native bool properties: neighbours in `StaticConstructor` get successive bit masks, so a C++ default of 1 is wrong for the second. Keep another type between them.

Test overrides, live, empty = menu value: `debug.ut99.openal` 0/1, `openal_mode` 0 speakers/1 headphones/2 HQ, `openal_reverb` 0/1/2, `openal_occlusion` 0/1. `debug.ut99.audio_stats` 1 logs every 10 s (`logcat -s UT99Audio`), both mixers: CPU time, late blocks (output queue found empty: an audible gap), samples over full scale, sound update time on the game thread, frame rate and slow frames.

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
| Headphones | `ALC_STEREO_HRTF_SOFT`, 32-sample filter | Per-sound HRTF: front/back and height. |
| Headphones HQ | the same, all 64 samples | Fuller bass end of the filter. Data set is embedded, 160 KB, 48 kHz. |

The first "Headphones" mode was `hrtf-mode = ambi1`. Dropped: dull, and the gun seemed to come from behind. Per-sound HRTF at 32 samples costs little more (bench below).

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
- `ALSOFT_STL_HARDENING=None` (now in the build script) saves about 10% of the mixing time.
- Not tried yet: linear resampling, flush-to-zero comparison.

The table is from the first version (`ambi1`, hardening on). Newer in-game figures are in "Play test follow-up".

## Play test follow-up (`measured`, 2026-12-24)
Bot matches with 15 bots, HQ or standard headphones, map reverb and muffling on, stats every 10 s.

- Separate render lock against the old shared lock (six maps/matches, switched live): game-thread sound update about 0.45 ms with the old lock, 0.25 ms with the new one. Frame rate and slow frames did not differ clearly, so the lock was not shown to cause the reported slowdowns.
- Original mixer / headphones / HQ, switched live in DM-Pressure and CTF-LavaGiant: game thread 43% of a core in all three; all threads 115 / 127 / 129%; 59.7 to 59.9 fps in settled windows. The reported slowdown was not reproduced.
- Headphones 9 to 17% of a core, HQ 14 to 23% with 6 to 16 voices.
- No late block in steady play, only one at each map load and ten on Home/resume, so the output queue stays at 2. Samples over full scale did occur, tens to hundreds per 10 s; they used to be cut off and are now softened. That is the likely cause of the crackles (`guess` until heard).

## Bench
`tools/audio_bench.cpp` times the library on the tablet without the game. Share of a 512-frame block, 12 moving voices (`measured`):

| Mode | hardening on | off |
|---|---|---|
| Speakers | 2.1% | 2.1% |
| Speakers, reverb | 4.3% | 3.9% |
| `ambi1` (old light mode) | 5.0% | 4.5% |
| `ambi2`, 32 / 64 samples | 7.2 / 9.0% | 6.6 / 8.2% |
| `ambi3`, 64 | 14.6% | 13.2% |
| Full HRTF, 32 / 64 | 8.2 / 11.4% | 7.4 / 10.2% |
| Full HRTF, reverb, 32 / 64 | 10.4 / 13.6% | 9.3 / 12.0% |

Build with the NDK's `clang++ --target=armv7a-linux-androideabi24 -mcpu=cortex-a15 -mfpu=neon-vfpv4 -O2 -static-libstdc++ -I third_party/openal-soft/include tools/audio_bench.cpp -ldl`, push it with `libopenal.so` to `/data/local/tmp`, run `audio_bench <lib> [voices] [seconds]`.

## Build
`ALSOFT_UTILS`, `ALSOFT_EXAMPLES`, `ALSOFT_INSTALL`, `ALSOFT_BACKEND_OPENSL`, `ALSOFT_BACKEND_OBOE` off; `ALSOFT_EMBED_HRTF_DATA`, `ALSOFT_REQUIRE_NEON` on. LGPL v2: keep it a separate `.so`, ship the license text and a link to the source. K1 flavor only at first.
