# Original auxiliary-camera texture passes through librw

## Scope and original evidence (2026-11-07)

`RenderDevice::downsampleTexture` and `filterTexture` now execute the existing
shared `CameraTexturePass` game functions (5FDA60, 5FDC80, 5FDB60). Pass order,
quad vertices, reciprocal far clip and offsets 0.5/N, 1/N and 0 are unchanged.
No RenderWare sampler/filter algorithm was rewritten. Original runtime DLLs
are not production dependencies.

The active IDA input and disk EXE bytes were checked; hashes and original Q01
auxiliary draws 42..46 are in:
H:/PAL4/artifacts/librw-texture-pass-20261107/original-evidence.json.
Those draws use XRGB, WRAP, LINEAR without mipmaps, ONE/ZERO blending, disabled
depth/fog, alpha GREATER/ref0 and cull CW (D3D enum 2, not CCW enum 3).
The original 64-to-32 reduction precedes two ping-pong filter iterations.

The public device interface references only portable target objects. Native
adapter `src/librw/texture_pass.cpp` translates original field reads and RW
states to real librw rasters/camera and Im2D. Call-local logical identities
retain the shared 32-bit interface without truncating host pointers or
constructing an emulated GPU/heap. Unsupported operations throw; resource
allocation stays with the backend. This is a game-to-library adapter, not a
second implementation of the original library.

Processing requires an idle current device, no pending main frame, two distinct
same-device square targets, and equal dimensions for repeated filtering. It
never clears targets, swaps the window, changes camera pose/clip, or replaces
the caller's selected framebuffer/depth pair. RAII ends an active auxiliary
update and restores target pointers and renderer state. Passes complete before
the next normal scene frame. Iteration zero executes the original no-draw path.

## D3D9 sample-center boundary

Im2D has its own screen transform and does not consume the camera's devProj.
Moving quad geometry by half a pixel lost the upper row under GL edge coverage;
that real failed output remains under `sdl-before-pixel-center-fix`.
The adapter keeps full-target coverage and subtracts half a destination pixel
in UV coordinates only when D3D9 sample centers are selected. The original
shared vertex construction is unchanged. This conversion was accepted only
after comparison to the independent D3D9 system API on identical inputs.

## Verification boundary

`d3d9_alpha_oracle/texture_pass.cpp` is a hidden, nonactivating Windows API
oracle with zero Present calls. It calls the same proven game functions, while
its actual rendering uses system D3D9, independently of librw/GL and without a
game DLL. The original capture supplies its states. An asymmetric opaque 64x64
texture exercises direction, high-frequency boundaries, downsample and 0/1/2/4
filter iterations. The GL contract uploads the same input in framebuffer row
order, reads actual GPU pixels, and verifies target/state preservation and
rejected active/pending/alias/mismatched calls.

Each comparison exports a side-by-side image and unregistered absolute RGB
difference image. This verifies a controlled game texture-processing stage;
it is not an original character silhouette or full-scene image acceptance.
Production shadow DFF loading, shadow light/camera preparation, mask clump
rendering and shared collision/sector projection remain to be bound and checked
against the original game on the same camera, pose and time.

The GL standard runner now includes `texture-pass` (19 cases with chapter
baseline). Cross-platform compilation and final results are recorded under
H:/PAL4/artifacts/librw-texture-pass-20261107/integration-audit.json.
Apple validation remains deferred because the user has no Apple environment.

Final controlled comparisons: all 12 D3D9-versus-SDL/EGL images are byte-exact
(including alpha) on the current Mesa D3D12 / RTX 4080 SUPER renderer, with no
alignment or tolerance. Original helpers' CPU contracts, target context-loss
regression, 19 standard GL cases, Android x86_64/ARM64 builds and 19 Switch
source syntax-only checks pass. ES3 fixture upload was corrected to RGB/RGB8
base-format matching; the failed RGBA upload diagnostic remains in the evidence.
No new APK/NRO or device deployment was performed. This is controlled-stage
acceptance on this renderer, not a universal GPU or full game acceptance claim.
