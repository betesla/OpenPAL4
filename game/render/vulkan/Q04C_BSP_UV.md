# Q04C original BSP diffuse UV sentinels

The original Q04/Q04C BSP (SHA-256 `79fec5ba08d2692deba232ac85c865908e113d2b6b1c72cdf970032c81475454`) has 24 source vertices whose UV0 components are both `0x7fffffff`. They are referenced by 20 triangles: 18 all-sentinel and two mixed with finite vertices. The affected original materials are 201 (`wuding_01`) and 253/327 (`zjqiang`); all three carry lightmaps and no UV animation.

The Vulkan scene bridge retains the BSP source bits and assigns UV (0,0) to the entire affected upload triangle, recording positive-sentinel and mixed-triangle counts. This is a deterministic fallback; unlike the existing M01 all-ones case, this positive-NaN pattern has not been compared with an original D3D9 pixel oracle. Other nonfinite bit patterns, unrecognized material types, and UV animation combinations remain rejected. The GL bridge retains its prior strict policy.

`pal4-vulkan-scene-lightmap-contract` tests the positive-sentinel mixed/all cases, original source preservation, a NaN/infinity negative control and GPU readback. Real Q04C scene loading and original same-camera parity remain separate validation gates.
