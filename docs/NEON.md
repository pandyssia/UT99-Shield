# NEON vertex lighting

Status: on by default. It matched the scalar result on the device (max error 0.00000 over 1600 vertices), but lighting was only about 0.16 ms per frame, so the speed gain is negligible.

`FLightManager::LightBatch` (`Render/Src/UnLight.cpp`) lights 4 mesh vertices per iteration with NEON. It replaces the per-vertex scalar `Light()` call in both mesh paths (`UnMeshRnLOD.h` for bot/LOD meshes, `UnMeshRn.cpp` for classic meshes). Fog and projection stay scalar.

- Same formula as `Light()`: diffuse, specular, radial falloff, ambient. Reciprocal and rsqrt use hardware estimates with two Newton steps.
- Falls back to scalar for unlit meshes, editor highlighting, and the last 1-3 vertices of a batch.
- A/B test without rebuilding: `adb shell setprop debug.ut99.noneon 1`, restart the game, play the same scene. Set it to `0` to turn NEON back on.

Not done yet: vectorized normal normalization, projection, `GetFrame` vertex transform, and the driver vertex copy.
