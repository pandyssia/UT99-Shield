# Vulkan 1.0

Format of each entry: **what to do.** Why. Exceptions. `evidence`. Entries are `measured` unless tagged. Full numbers: `k1-reference.md` 2a, and 2c phases 5 and 6. Shader, texture, overdraw and compression advice in `rendering.md` applies here too.

## Is Vulkan the right choice?
- **Choose it only if draw-call CPU cost is the measured limit and shaders are light.** Draws cost 2.6 to 11x less CPU than in OpenGL, but shader math ran about 35% slower (144 to 157 against 238 GFLOPS), and pixel work was no faster. Time your real shaders in both first.
- **Do not expect bit-identical results between the two.** Compute math matched exactly; vertex math did not.

## Device and extensions
- **Request Vulkan 1.0 and enable only what enumeration reports.** The driver is 1.0.24 with four device extensions: `VK_KHR_swapchain`, `VK_KHR_sampler_mirror_clamp_to_edge`, `VK_NV_dedicated_allocation`, `VK_NV_glsl_shader`. Everything else needs a runtime check and a fallback. `verified-log`
- **Do not count on debug labels in captures.** `VK_EXT_debug_marker` and `VK_EXT_debug_utils` are absent; only `VK_EXT_debug_report` exists. There are no layers.
- **Avoid 16-bit integers, storage-image reads without a declared format, and sparse residency.** All unsupported. `verified-log`
- **Keep FP64 and int64 out of hot shaders.** About 12 GFLOPS and 11 Gops/s.

## Memory
- **Choose memory types by property flags, never by index.** There is one heap of about 1.28 GiB with four types. `verified-log`

| Use | Type | Watch out |
|---|---|---|
| GPU-only data | Device-local | |
| Per-frame CPU uploads | Host-coherent, written in order | Never read it on the CPU: 0.14 GB/s |
| Readback, large CPU-built data | Host-cached | Flush and invalidate in multiples of 64 bytes (`nonCoherentAtomSize`). Without that, 80 to 92% of values were wrong. 30% slower for the GPU |

- **Suballocate from large blocks and stay well under about 400 MB in total.** Each small allocation used about 74 KB of RAM, and Android killed the app at a 384 MB allocation with about 645 MB free. Do not rely on `maxMemoryAllocationCount`.
- **Keep staging buffers.** A new 32 MB buffer per transfer made readback 6x slower than OpenGL's mapped read.

## Pipelines and commands
- **Use a pipeline cache.** 0.3 to 0.5 ms against 6 to 16 ms cold. Check `pipelineCacheUUID` and the driver version, and discard it on a mismatch.
- **Sort draws by pipeline.** Each change costs about 0.7 µs of GPU front-end time. Frequent changes also moved about 3 ms into `vkQueueSubmit` per 10,000 draws.
- **Pass per-draw data with dynamic uniform offsets, not push constants.** 0.14 against 0.31 µs of GPU time per draw.
- **Record inline on one thread.** Secondary command buffers on 4 threads were no faster and cost 45% more GPU time per draw. Exception: profiling shows a gain.
- **Do not expect the 16 queues to run in parallel.** They serialize. Put independent compute in one command buffer and leave out unneeded barriers: dispatches without a barrier did overlap.

## Render targets and swapchain
- **Check formats with `vkGetPhysicalDeviceFormatProperties`.** R5G6B5, RGBA16F and B10G11R11 report attachment support at runtime.
- **Do not use `S8_UINT`.** It is unsupported. Use D24S8 or D32F_S8. `verified-log`
- **Clear compressed targets at frame start.** A clear of color + D24S8 costs about 0.22 ms at 1920x1200.
- **Do not count load op DONT_CARE as a gain.** It saved nothing over LOAD. Keep it for other devices.
- **Use 1, 2, 4 or 8 MSAA samples and time the resolve.** 4x cost about 2.2 to 2.3 ms with incompressible content. A resolve attachment and `vkCmdResolveImage` cost the same.
- **Use FIFO, or MAILBOX on purpose, and handle `currentTransform` = ROTATE_90.** Only these two modes exist. FIFO held 59.9 fps. The cost of IDENTITY is `unverified`.

## GPU timing
- **Calibrate timestamps.** The driver reports 3 ns per tick; the real value is about 2.606 ns (a 384 MHz counter), so the reported period overstates times by 15%.
