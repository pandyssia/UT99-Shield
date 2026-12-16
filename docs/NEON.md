# NEON vertex lighting

Status: written, not yet measured on the device.

`FLightManager::LightBatch` (`Render/Src/UnLight.cpp`) lights 4 mesh vertices per iteration with NEON. It replaces the per-vertex scalar `Light()` call in both mesh paths (`UnMeshRnLOD.h` for bot/LOD meshes, `UnMeshRn.cpp` for classic meshes). Fog and projection stay scalar.

- Same formula as `Light()`: diffuse, specular, radial falloff, ambient. Reciprocal and rsqrt use hardware estimates with two Newton steps.
- Falls back to scalar for unlit meshes, editor highlighting, and the last 1-3 vertices of a batch.
- Self-check: for the first 400 batches it compares against the scalar result. The max absolute error is logged to logcat (tag `UT99Perf`) and written to the summary as `neon_light_max_err`. Expect below about 0.001.
- A/B test without rebuilding: `adb shell setprop debug.ut99.noneon 1`, restart the game, play the same scene. Set it to `0` to turn NEON back on.
- Compare `light_ms`, `mesh_ms` and the over-20-ms share in `tools/perf_summary.py` output.

Not done yet: vectorized normal normalization, projection, `GetFrame` vertex transform, and the driver vertex copy.
