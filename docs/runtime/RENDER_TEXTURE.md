# librw owned render targets and parallel camera

## Scope (2026-11-07)

This is backend infrastructure for the original character shadow pipeline.
It does not enable production shadows or claim original shadow equivalence.
The original game flow remains CameraRenderPass / CameraTexturePass and the
shared ground projector; no replacement circle shadow or resampling algorithm
is introduced. UI migration stays separate.

`portable/render_texture.h` declares an owned RGB8/RGBA8 color/depth target.
`RenderBackend::createRenderTexture` creates it; `RenderDevice::setRenderTarget`
selects it, with null restoring the main composition target and its dimensions.
No RW raster, GL framebuffer, native context or platform header crosses this API.
Allocation and selection require an idle current device, after completing any
pending pass with endFrame/present. Invalid sizes, formats, foreign objects,
active-frame changes and pending-frame changes are rejected before selection.

The GL3 adapter uses librw CAMERATEXTURE and ZBUFFER rasters. It checks device
texture/renderbuffer size limits before allocation. RGB8 matches the opaque
shadow-mask storage requirement; RGBA8 is explicit, not an implicit override.
The target facade leases the device; the device retains only selected native
raster data. Destruction detaches camera references before releasing selected
data, then stops the engine. This avoids a device/target ownership cycle.
A target may outlive its backend facade; retirement still needs the original
current context, or the existing explicit context-loss notification.

Offscreen pass completion never swaps the SDL window. The main target retains
its existing borrowed/owned presentation policy. A target switch does not
implicitly restore the camera: callers explicitly set the next pass camera.
RenderCamera defaults to perspective for existing consumers; parallel maps
directly to librw Camera::PARALLEL, and every setCamera explicitly selects its
projection. Existing D3D9 sample-center adjustment uses selected dimensions.

## Verification

Shared GPU contract: tools/librw_gl3_probe/render_texture_contract.h.
SDL wrapper: pal4_librw_gl3_render_texture_contract (offscreen only).
Native EGL ES3 wrapper: pal4_librw_host_render_texture_contract.
Tests render actual red/blue geometry with depth, compare orthographic output
at two depths exactly, require perspective to differ, check RGB/RGBA targets,
reject invalid calls, release selected facades, restore main dimensions/draw,
and verify final engine retirement. Native EGL additionally destroys/replaces
the real context while a target remains selected, retires old resources, checks
replacement-context texture/framebuffer/renderbuffer sentinels, then repeats
target rendering.
The standard GL3 validation runner includes the new target contract; all 18
cases with the verified linear-world chapter baseline passed. Android x86_64
and ARM64 modules compiled successfully.
Evidence directory: H:/PAL4/artifacts/librw-render-target-20261107.

## Remaining shadow integration

Bind real shadow DFF resources, light/camera preparation, original clump mask
render, stereo downsample and ping-pong passes, then shared collision/projector
and sector draws. Texture downsample/ping-pong sampling is now implemented and independently
checked; see [texture-camera passes](TEXTURE_CAMERA_PASS.md). Shadow-specific
resource/mask/projection adapters still need implementation and original
same-input evidence. These prerequisite tests
are not a shadow-mask or final scene acceptance gate.
Apple SDK compilation and device validation require an Apple build environment;
the user has none at present, so those checks remain explicitly unverified.

Final verification: SDL desktop GL and native EGL ES3.0 ran on Mesa D3D12 /
NVIDIA GeForce RTX 4080 SUPER. Additional alpha-format and replacement-context
object sentinel checks passed with -Wall -Wextra -Werror. Linux real menu/new-game
smokes passed. Seventeen affected Switch source files passed devkitA64 syntax-only
checks; no application ELF/NRO or deployment was performed. Authoritative result:
H:/PAL4/artifacts/librw-render-target-20261107/integration-audit.json.

Real original actor resource/mask stage is now available at the backend boundary;
see [actor shadow mask](ACTOR_SHADOW_MASK.md). Production camera/callback/projector
binding remains incomplete. This supersedes the earlier statement that no mask
clump drawing is available at all; it does not supersede the original acceptance gate.
