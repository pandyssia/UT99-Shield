# Rendering: OpenGL ES, shaders, textures

Format of each entry: **what to do.** Why. Exceptions. `evidence`. Entries are `measured` unless tagged. Full numbers: `k1-reference.md` 2c, phases 2, 3 and 6.

## Extensions
- **Do not rely on `QCOM_tiled_rendering`, `EXT_multisampled_render_to_texture` (1 and 2) or `EXT_shader_framebuffer_fetch`.** They are absent. Check at runtime and have a fallback. `verified-log`
- **Do not plan on depth clamp or depth bounds.** `EXT_depth_clamp`, `NV_depth_clamp` and `EXT_depth_bounds_test` are absent too. For shadow volume caps, use an infinite far plane. `observed`; advice `knowledge`
- **Use only the LDR profile of ASTC.** ASTC HDR is absent, and OpenGL lists no BPTC. `verified-log`
- **Confirm ETC2 with a test texture.** It is core in ES 3.x and has no extension string. `knowledge`
- **Use these where they help; all are present:** buffer storage, multi-draw indirect, base instance, instancing, program binaries, timer queries, copy image, float and half-float color buffers, `KHR_debug`, `KHR_no_error`. `verified-log`
- **Use `GL_KHR_no_error` only in release builds,** after validating with errors on. It needs `EGL_KHR_create_context_no_error`. `unverified`

## Shaders
- **Do arithmetic in floats, not `int`, `ivec` or `uint`.** Integer multiply, shift and int/float conversion run at about a sixth of the float rate. `knowledge`, direction `observed`
  - Typical places: emulated fixed-function hardware, fixed-point ports, bit packing, hashes, noise.
  - Floats hold integers exactly up to 2^24, so 8-bit color math fits. Keep values as 0 to 255 floats, round once at the end, and match the original's rounding direction.
  - Keep integers where bits matter: masks, wraps, exact compares, `texelFetch` coordinates.
  - 8-bit textures and render targets are not integer math. Fixed hardware converts them.
- **Do not use `mediump` or `lowp` for speed.** Both compute as FP32 at the same speed. Keep them for other GPUs, but do not rely on their overflow, rounding or clamping.
- **Limit `discard` to materials that need it, and draw those after solid ones.** A discarding draw that writes depth cannot write it early. `knowledge`
- **Do not depend on denormals or on `log` close to 1.0.** Denormals flush to zero, and the `log` error exceeds the ES limit there.

## Programs
- **Do not compile or link in the frame loop.** A cold build takes 7.5 to 13.6 ms.
- **Cache programs with `glGetProgramBinary`.** Loading takes 0.2 to 0.35 ms. Put `GL_VERSION`, `GL_RENDERER` and the build fingerprint in the cache key.
- **Plan for the cache when you change generated shader text.** Every cached program becomes invalid. With many variants, prepare on a low-priority thread, keep finished programs across restarts, and store a "list complete" mark so that starts do not re-check everything. `observed`

## Draw calls and data
- **Batch draws.** One costs about 0.45 µs of CPU, or 0.83 with a uniform update. Instancing or `glMultiDrawArraysIndirectEXT` removes nearly all of it.
  - Do not multiply this figure by your draw count. Draws that also change program, textures and constants cost many times more in real frames. `observed`
- **Sort by program.** Switching on every draw costs about 7.7 µs of CPU each.
- **Stream vertices and uniforms through a persistently mapped buffer,** not `glBufferData` per batch. Coherent and explicitly flushed mappings are equally fast. `observed`
- **Keep heavy CPU copying away from fill-heavy passes.** `memcpy`, decompression or skinning at the same time slowed such a pass by 30 to 37%.
- **Keep `glReadPixels` and `glFinish` out of the frame loop.** They stall. Read back through a pixel buffer. `knowledge`

## Fill, overdraw and blending
- **Draw opaque geometry front to back, or use a depth pre-pass for costly shaders.** 15x faster than back to front with 16 layers. Reduce overdraw before tuning shaders.
- **Count full-screen blended passes.** At 1920x1200 an opaque layer costs 0.68 ms and a blended one 1.39 ms with real content, so about 12 fill a 60 Hz frame.
- **Test blending with realistic content.** Flat colors blend almost free because of frame-buffer compression.
- **Start every frame and every reused render target with `glClear`.** Compression stays off over old content: a flat layer cost 1.10 ms instead of 0.70. A scissored clear is enough. `glInvalidateFramebuffer` alone is not.
- **Keep blended or re-sampled targets smooth within 4x4 pixel blocks, in every channel including alpha.** Gradients and noise up to 8 levels blend almost free; detail at 1 to 2 pixels costs 2x. Keep dither and grain to about ±4 codes, or apply them in the last pass.
- **Against banding, dither where the shader rounds to 8 bits.** Banding can also come from light rounded to 8 bits before it multiplies a texture, or from many blended light passes adding up in an 8-bit target; there, add noise of half a step to the blended draws. That was cheaper than an RGB10_A2 target. `observed`
- **Avoid RGBA16F targets.** They run at half the RGBA8 rate. R11F_G11F_B10F and RGB10_A2 fill at full speed but also blend at half rate.
- **Do not count `glInvalidateFramebuffer` as a gain.** It saved nothing here. Keep it for tile-based GPUs.
- **Run upscalers and other full-screen passes once per new frame,** not once per vsync. `knowledge`

## Stencil shadow volumes
- **Draw front and back faces in one pass with two-sided stencil** (`glStencilOpSeparate`). It saves draw calls and CPU time. Use wrapping increment and decrement: saturating ones give wrong counts once the passes are merged. `observed`
- **Use z-pass counting when the camera is clearly outside the volume, z-fail otherwise.** Z-pass skips hidden shadow fill and saved GPU time where volumes cover much of the screen. Keep z-fail if the camera or its near plane may be inside, or if the volume was built for z-fail and reaches the far plane. `observed`

## MSAA
- **Use a multisampled renderbuffer and a resolve blit.** Render-to-texture MSAA is absent. `verified-log`
- **Compare it with post-process anti-aliasing or a lower render resolution.** 4x added about 2.9 ms at 1920x1200 in a simple scene, 2.2 ms of it the resolve. The cost grows with resolution and small triangles, and with blending and overdraw (`knowledge`). In frames with many light and shadow layers it cost several times as much, and SMAA 1x was far cheaper (`observed`).

## Textures
- **Use compressed textures.** They sample 1.6 to 3.4x faster than RGBA8. Check the extension string or a test load first.
- **At 8 bits per pixel prefer ETC2 RGBA8 + EAC.** ASTC 4x4 was about 50% slower at 1:1 (random content). Use ASTC for larger blocks.
- **Compress offline.** Doing it while loading costs CPU time. `knowledge`
- **Give minified textures mipmaps.** Without them, 4x minification was 12x slower.
- **Cap anisotropy at 2x to 4x.** On a steep floor each doubling added about 0.8 to 1.2 ms per full-screen pass; 16x cost 4.2x trilinear.
- **Do not sample RGBA16F heavily.** It costs about 2x RGBA8.
- **To replace a texture in use, build a new one with all its storage and swap it in.** This was faster than redefining the old one. Spread uploads over several frames. `observed`
