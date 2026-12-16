# Audio latency (UT99-Shield)

Problem: several hundred ms between an in-game event and its sound.

Evidence (logcat on the Shield, Android 7.0): `AUDIO_OUTPUT_FLAG_FAST denied by client; track 22050 Hz, output 48000 Hz`, `frameCount 1896`. The game opened a 22,050 Hz stream on a 48,000 Hz device. Android then resampled it on its normal mixer path, with about 86 ms of buffering as a floor. On top of that, the game kept up to three 46 ms buffers queued (`Latency=40` rounded to 1024 samples).

Changes (`Audio/Src/AudioCoreLinux.cpp`, `AudioMixer.cpp`):
- Open at 48,000 Hz so Android can use the low-latency FAST track.
- 512-sample device buffers (10.7 ms) instead of 1024 at 22,050 Hz (46 ms).
- Keep at most 1 extra buffer queued (was 2).
- Mixer thread runs at time-critical priority so short buffers don't underrun.
- New linear-interpolation resampler for sound effects (22,050 / 11,025 / 44,100 Hz to 48,000 Hz). The old integer-ratio code is still used where it applies.
- The ini `OutputRate` and `Latency` are ignored on Android. Overrides without a rebuild (restart the game after setting):

```text
adb shell setprop debug.ut99.audio_rate 48000      (or 22050 for the old behavior)
adb shell setprop debug.ut99.audio_samples 512     (128..2048, power of two)
adb shell setprop debug.ut99.audio_queue 1         (1..4 extra buffers)
```

If you hear crackling, raise `audio_samples` to 1024 or `audio_queue` to 2. Check the log line `Android SDL audio opened: ...` and that `FAST denied` is gone:

```text
adb logcat -d | grep -i -E "AudioTrack|audio opened"
```

Result: the log shows `AUDIO_OUTPUT_FLAG_FAST accepted`, and the delay is gone by ear. Music (libxmp) follows the output rate. In the main menu the mixer thread, which includes music, used about 1.7% of one core at 48 kHz (1.0% at 22,050 Hz), and all audio threads together about 4%. A fight with many simultaneous sounds was not measured.
