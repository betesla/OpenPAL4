# Raster coverage investigation

2026-11-10: strict Android coverage parity remains open. No geometric bias,
overscan, edge mask, sample-location substitution or tolerance is introduced.

The fog investigation found a top-row difference even with fog disabled.
`raster_coverage_fixture.h` now supplies the identical20 world-space triangle
inputs to the public system-D3D9 oracle and actual librw Im3D pipelines.
Depth1024, identity world/view, the same perspective clipping, white diffuse,
black clear, no fog/depth/blending/culling. The fixture covers full-viewport
and inset rectangles, X/Y offsets of -0.5,-1/256,0,+1/256,+0.5 pixels.
Every frame remains800×600. All input vertices are retained unchanged.

The D3D9 reference is hidden/nonactivating and never calls Present.
GL captures exercise both the existing explicit D3D9 half-pixel projection
conversion and unmodified OpenGL projection. Both are diagnostic inputs;
an alternative projection is not selected as a new acceptance baseline.
Comparisons include every pixel, unscaled side-by-side and absolute RGB diff.

Evidence:
`H:/PAL4/artifacts/librw-original-targets-20261107/raster-coverage-20261110`.

SDL/offscreen provider is Mesa25.2.8 D3D12 on NVIDIA RTX4080 SUPER. Its current
half-pixel conversion matches all20 original-input D3D9 images exactly.
Android's provider is Android Emulator OpenGL ES Translator, SwiftShader4.0.0.1,
ES3.0; the same conversion matches6/20 images. Unmodified OpenGL matches12/20
on Android, so simply removing the correction does not solve the full input
set. The existing SDL conversion is not changed on the basis of selected cases.

Both GL providers report GL_SUBPIXEL_BITS=4; that query alone therefore does
not explain the difference or establish matching internal quantization.
Android does not advertise a clip-control/origin-switch extension in the
captured context. Driver names and capability text are observations, not
hard-coded runtime branches or a reason to excuse failed pixels.

The evidence separates a fog-independent coverage failure from the additional
Android fog/color numeric failures. Exact generic D3D9 coverage across these
providers is unproven. Further work requires an API-supported raster origin/
fill-rule solution or more precise producer evidence, not image alignment or
per-pixel replacement. The full renderer and first chapter remain unaccepted.
