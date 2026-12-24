# Optimization guide: Shield Tablet (Tegra K1), Android 7.0

For AI agents that write, tune or review code for this device. Read this file, then open **only** the file your task needs. Paths are relative to this file's folder.

**Device:** NVIDIA Shield Tablet / Shield Tablet K1. Four Cortex-A15 cores (32-bit `armeabi-v7a`, up to 2.2 GHz), Kepler GPU (192 cores, 4 ROPs, not tile-based), 2 GB RAM shared by CPU and GPU, 1920x1200 at 60 Hz, NVIDIA's Android 7.0 (API 24), OpenGL ES 3.2, Vulkan 1.0.24. Denver-based K1 devices are out of scope.

## Which file to open

| Task | File |
|---|---|
| OpenGL ES, shaders, textures, MSAA, render targets | `docs/rendering.md` |
| Vulkan | `docs/vulkan.md`, plus the shader and texture parts of `docs/rendering.md` |
| CPU code, threads, frame pacing, audio, memory, build flags, CUDA | `docs/cpu-and-system.md` |
| Finding a slowdown, profiling, judging a performance claim | `docs/measuring.md` |
| Looking up a number, limit, extension or source | `docs/k1-reference.md` (long: open one section) |
| Adding a finding to this guide | `docs/contributing.md` |

## The rules that matter most

1. **Find the limit before optimizing.** Compare GPU time with the busiest CPU thread. Work on the other side changes nothing visible.
2. **Use floats, not integers, for shader arithmetic.** Integer multiply, shift and conversion are about 6x slower. `knowledge`, direction `observed`
3. **Do not expect speed from `mediump` or `lowp`.** Both run as 32-bit floats. `measured`
4. **Draw opaque geometry front to back.** Up to 15x faster with costly shaders. `measured`
5. **Treat MSAA, blending and overdraw as the main pixel costs.** There is no tile memory to hide them. `measured`
6. **Give minified textures mipmaps, compress them, and cap anisotropy at 2x to 4x.** `measured`
7. **Batch draws and sort by program.** A program switch costs about 17 plain draws of CPU time. `measured`
8. **Never compile shaders during play.** Cache program binaries: loading is about 40x faster. `measured`
9. **Stream dynamic data through persistently mapped buffers, and never read them back.** `observed`; reading: `measured` in Vulkan
10. **Plan for four cores and slow memory reads.** Compute scales to 4 threads, memory reads only to 2. `measured`

## Evidence levels

Every statement carries one. Quote it when you use a number.

| Level | Meaning | What you may do |
|---|---|---|
| `verified-log` | From an on-device OpenGL ES log or Vulkan `vkjson` dump | Enforce. May fail a check |
| `measured` | Isolated test with the K1Bench app on this device | Treat as fact for this device. Warn, never fail a check |
| `observed` | Seen on this device in real use | Trust the direction, not a size. Warn or suggest |
| `source-cited` | From a source listed in the reference | Warn. May fail a check only if a rule says `error` |
| `knowledge` | Not checked by us | Suggest only |
| `estimate` | Arithmetic or rule of thumb | Hint only, never state as fact |
| `unverified` | Not known | Assume nothing. Ask for device data |

A measured cost says what *can* be slow. Whether it matters in a given project depends on that project's limit.

## Reviewing a change

1. Run `python3 <guide folder>/tools/k1_lint.py --root <project folder> --format github` (add `--changed-files <list>` for a pull request). Do not repeat its patterns by hand. `--list-rules` prints all rules.
2. Judge each hit: real problem, or test, tool or commented-out code? A hit is a prompt, not proof. The script does not recognize shader code that C++ builds from strings, so check that by hand.
3. Compare the change with the topic files it touches. Raise those points as **questions**, not defects.
4. Name the evidence level, and the K1Bench test when you quote a number.

## Using this guide in a project

Copy the folder into the project, for example as `docs/k1/`, and add this to the project's own `AGENTS.md` or `CLAUDE.md`:

```text
This project targets the NVIDIA Shield Tablet (Tegra K1). Before you write,
tune or review rendering, performance, threading, audio or native build code,
read docs/k1/K1-GUIDE.md and follow its table to the one file you need.
```
