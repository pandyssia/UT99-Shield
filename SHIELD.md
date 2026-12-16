# UT99-Shield status

Fork of [Andiweli/UT99-Android](https://github.com/Andiweli/UT99-Android) (remote `upstream`) tuned for the **NVIDIA Shield Tablet (Tegra K1, Cortex-A15, Android 7.0)**. Work is on `master`.

Device facts and rules: `AGENTS.md`, `docs/k1-reference.md`, `tools/k1_lint.py`.

## Where it stands (16 December 2026)

- The render thread, vertex ring buffer, NEON lighting and audio changes ran on the tablet. No visual problems were seen in play, and the render-thread build survived three Home/resume cycles.
- The temporary in-game profiler was removed afterwards. That final cleanup has not been run on the device.
- Not tested: changing resolution with the render thread on.

What changed and how to switch it off: `README.md`. Measurements: `docs/PERFORMANCE.md`. Possible later work: `ROADMAP.md`.
