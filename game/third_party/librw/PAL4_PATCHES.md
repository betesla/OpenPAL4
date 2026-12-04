# PAL4 integration

Upstream commit and pristine hashes are recorded in `UPSTREAM.json`. Only the
core source/CMake subset is vendored; examples, tools sources and assets are not.
License: MIT, see `LICENSE`.

Local patches:

- GL3 Skin base UV (`src/gl/gl3skin.cpp`, `shaders/skin.vert` and its generated
  include): consume the public MatFX UVTRANSFORM base matrix in the existing
  skin vertex shader. Identity bypasses the arithmetic; absent/non-UV effects
  reset the cached uniform, avoiding leakage into subsequent materials. The
  uniform registry suppresses unchanged uploads. No skin palette, lighting,
  source vertex buffer or material submission order is replaced. Dual texture
  blending and dual UV transforms remain unsupported by this addition. The
  actual-DFF contract uses matched SDK-transformed original UV operands as a
  baked reference; this is not original-EXE whole-frame acceptance. See
  `../../ports/runtime/ACTOR_UV_RENDERING.md` for evidence and production limits.

- Object-only Frame notifications (`src/frame.cpp`, `rwobjects.h`): factor the
  existing dirty-list insertion from full LTM invalidation. The new
  `updateObjectsOnly` retains animation-written LTMs during actor world entry
  and pose updates. Ordinary `updateObjects` keeps its previous full semantics.
  Native production world tests match all 14,381 original association members,
  order and sphere words; same-value instance transforms still invalidate the
  ordinary Frame tree. Existing 256-cycle world lifecycle tests also pass.

- Safe HAnim first-key references (`src/hanim.cpp`, `anim.cpp`): original PAL4
  ANMs contain stale negative predecessor metadata in their initial node band.
  The reader does not form out-of-array pointers for those values; null
  predecessors write an explicit -36 sentinel instead of null subtraction.
  The production adapter validates later references before reading. Eight real
  ANM memory roundtrips preserve numerical operands and evaluated palettes;
  original source bytes are retained unchanged. Writer library/build tags and
  undefined initial predecessor fields are not claimed byte-identical.

- HAnim modelling/Frame-LTM update flags (`src/hanim.cpp`): consume the existing
  public apply callback and hierarchy stack to publish modelling matrices and
  cached world LTMs. Modelling-only updates invalidate the ordinary Frame tree;
  LTM updates retain the animation cache instead of forcing its recomputation.
  Local palettes use a separate instance operand for world LTMs. No matched SDK
  private implementation body was copied. The same tool builds against public
  SDK APIs and librw: eight actual CPK DFF/ANM inputs, eight flag combinations,
  four lifecycle phases, 928 node records / 44,544 numeric matrix words agree.
  The held-original diagnostic reproduces all 29 observed node matrices when
  using the observed paused/running lifecycle phase. This does not establish
  production chapter wiring, NOMATRICES/subhierarchy behavior, or arbitrary
  unattached-node/object-callback combinations.

- Indexed Clump Frame ownership (`src/clump.cpp`, `rwobjects.h`): an optional
  `streamRead(Stream*, FrameList_*)` overload transfers the original indexed
  pointer array only after the complete Clump extension succeeds. The caller
  supplies an empty output, frees the array with `rwFree`, and borrows Frames
  owned by the returned Clump. The original single-argument entry remains.
  PAL4 validates original Atomic/Frame indices before render-only rewiring.
  Late outer-extension failure now releases geometry references and the Frame
  pointer array exactly once. Sixteen actual CPK main/shadow DFFs cover indexed
  parents/Atomic bindings, GPU skin payloads, and both overloads rejecting a
  missing outer extension with restored resource counts. Allocation failures
  and arbitrary malformed-stream recovery are not established by this test.

- SDL2 host context adoption (`src/gl/rwgl3.h`, `src/gl/gl3device.cpp`): optional
  EngineOpenParams.borrowedWindow/borrowedContext require an already-current
  caller pair. Library initialization loads the appropriate GL entry points
  without creating a second window/context. Stop/close retain caller objects;
  they only balance the library's own SDL video initialization. Normal owned
  window behavior is unchanged. Device teardown deletes its VAO and optional
  uniform buffers even when the context remains alive in the host. The borrowed
  context contract covers two generations, actual scene draw/readback, caller
  texture/window survival, and post-shutdown host rendering. It is not a proof
  of arbitrary device-init rollback or recovery after context loss.

- Borrowed host framebuffer (`src/gl/gl3raster.cpp`, `gl3device.cpp`, `rwgl3.h`):
  `setCameraFramebuffer` borrows the host FBO and attachments; zero restores the
  window target. Raster create/copy initializes externalFramebuffer. Replacing
  a target detaches the library's old fboMate bookkeeping so shutdown cannot
  detach the host depth attachment. External target rectangles use raster size;
  the adapter updates capture/projection dimensions to the actual target size.
  Framebuffer cache is invalidated because the host may bind raw GL objects.
  The 640x480 FBO contract checks attachment ownership and return to 800x600.

- Host/library GL state barrier (`src/gl/gl3device.cpp`, `rwgl3.h`):
  `restoreDeviceState` invalidates cached render state, texture units, framebuffer
  and shader, restores library VAO and clears host sampler bindings. Borrowed
  devices apply the barrier before each frame; host presentation/UI can change
  raw GL state between frames. The contract contaminates host state and checks
  redraw plus host VAO survival. Borrowed-device present does not swap buffers:
  the host finishes UI/blit and swaps once. This does not establish arbitrary
  third-party raw GL state restoration. The adapter now also exposes the
  platform-free resumeAfterExternalDraw boundary within an active frame: it
  ends/restarts camera update without clearing, invalidates cached viewport,
  restores target/camera and reapplies sample-center conversion once. The FBO
  contract checks retained color, rear-geometry depth occlusion, a contaminated
  viewport and two consecutive resumes. This allows the actual menu order
  world -> legacy particles -> librw transparent clouds to remain intact.

- GL3 Im3D dynamic submission (`src/gl/gl3immed.cpp`, `rwgl3.h`): bind the
  Im3D VAO instead of Im2D, size the non-indexed vertex upload for the requested
  count when it exceeds the initial 10000, and add a borrowed im3dOverrideShader
  analogous to the existing Im2D hook. PAL4 restores that pointer after every
  submission and reuses its material Shader. The effect contract reads the
  actual GPU buffer allocation for 10002 vertices, verifies geometry and
  resource/device lifetime, and compares eight images to the existing GLES
  path. Indexed Im3D capacity is unchanged and is not used by this adapter.

- Texture U/V address setters (`src/gl/gl3device.cpp`): compare native cached
  address mode with !=, not ==, before updating GL. The old condition left
  newly requested Clamp textures in Repeat. A patterned RGBA texture/UV effect
  exposed a real edge mismatch; after correction the same-input eight image
  contracts are byte-identical. Existing fixed Q01 images remain unchanged.

- GL3 device recreation (`src/gl/gl3shader.cpp`, `src/gl/gl3device.cpp`):
  destroying the active Shader clears its borrowed cache pointer and unbinds
  the program. Device state reset invalidates context-local texture/FBO names
  before rebinding white textures. Reused names in a new context previously
  skipped stage-1 binding and rendered the second-generation triangle black.
  The bridge contract now runs all material/readback/lifetime cases across two
  complete initialize/stop/close/term generations in one process.

- `src/gl/gl3raster.cpp`: ordinary RGBA AUTOMIPMAP textures expose the full
  generated GPU mip chain through GL_TEXTURE_MAX_LEVEL while retaining the
  upstream base-only CPU lock/stream interface (`getNumLevels()==1`). The GL3
  mipmap contract reads the actual 8x4, 4x2, 2x1 and 1x1 GPU levels and texels.
  Compressed/DXT autogeneration is not changed or covered by that contract.

- GL3 probe material integration (`src/gl/gl3device.cpp`, `rwgl3.h`): expose
  checked texture-stage raster and sampler-state get/restore wrappers around
  the existing library cache. Invalid stages outside [0,8), null snapshots,
  invalid sampler enums and non-GL3 rasters fail without changing state.
  The PAL4 material pipeline restores stage 0/1 through these wrappers, avoiding
  raw GL bindings that would desynchronize librw's cache. No rendering algorithm
  or ownership transfer is introduced by these borrowed-pointer accessors.

1. `src/uvanim.cpp`: range-check the streamed previous-frame index before
   forming a C++ pointer. Invalid values become `nil`. Original PAL4 ZJM UVA
   first frames contain an unused invalid previous value; the original SDK
   oracle still returns a one-node animation and valid matrices. PAL4's adapter
   validates topology before calling the library; later frame links must be
   valid, ordered, unbranched predecessors. No interpolation math was changed.
2. `src/engine.cpp`: optional `LIBRW_NO_IMAGE_FILE_FORMATS` suppresses automatic
   image codec registration. PAL4 enables this for NULL and opt-in GL3 targets,
   preventing a second incompatible LodePNG implementation from entering the
   final executable. NULL does not create GPU resources; GL3 does create real
   images/rasters/textures from already-decoded CPK payloads. Neither requires
   librw to register a second file-based PNG codec.

The portable adapter uses library interpolation/apply/matrix operations and
reduces absolute time before calling `addTime` because upstream resets to time
zero when it crosses duration. SDK reference keeps the remainder and preserves
the exact duration endpoint. Missing materials/unsupported dictionaries fail
explicitly instead of creating upstream dummy animations.

Android packages `res/raw/librw_license.txt`; R36S packaging copies `LICENSE`
into its notices directory. Include the same MIT notice when preparing a
Switch release containing this library; this change has not produced one.

## Native HOST context provider (2026-11-07)

LIBRW_GL3_GFXLIB=HOST adds externally owned context callbacks in rwgl3.h,
rwgl3impl.h and gl3device.cpp. It obtains current validation, procedure addresses
and actual drawable size from the host; no window/context ownership. Present is
optional; PAL4 leaves it to the host. CMake/package templates skip SDL/GLFW and
desktop OpenGL dependencies. Installed package consumption remains untested;
PAL4 uses LIBRW_INSTALL=OFF.

Engine open/start propagate DEVICEOPEN/DEVICEINIT rejection before subsequent
allocation/plugin construction. Native EGL fault injection covers these early
failures, not arbitrary partial GPU/shader initialization rollback.

PAL4 separates the common device from SDL and validates actual API/version before
loading GLAD. Device/resources require current context; rendering also requires
an active frame. Desktop timer queries cannot be selected from stale GLAD pointers
in ES. The no-legacy-GLES/UI EGL probe renders real Q01 RGB8/depth16 images exactly
matching the SDL baseline. See fresh/ports/tools/librw_host_probe/README.md and
H:/PAL4/artifacts/librw-context-20261107/ for evidence.

Normal rebind, two Engine generations, host texture retention and resource leases
pass. Owners must retire with the original context current; actual context loss,
Android Surface wiring and Apple builds remain open. Shader floor ES3.1/desktop3.3;
iOS ES3.0 remains unsupported. EGL belongs only to the test host.

## Explicit lost-context retirement (2026-11-07 follow-up)

This supersedes the preceding context-loss teardown limitation for the tested
HOST path, not full Android/Apple acceptance. notifyContextLost/isContextLost mark
the current Engine generation irreversibly. Raster, geometry, Shader, Im2D/3D and
device teardown still free CPU ownership but skip all GL deletion/state calls.
initOpenGL resets the flag only when a new Engine generation starts. The host
must retire every old owner before creating that generation; normal temporary
unbind is not a loss notification. PAL4's device rejects use after abandonment.

Geometry VAO destruction used glDeleteBuffers on the VAO namespace; use
 glDeleteVertexArrays instead. Normal GPU retirement and image regressions cover
the corrected path. Shader/current cache and device caches are reset for recreation.

Native EGL destroys an actual non-shared context with real Q01 owners alive,
creates a replacement and sentinels, then observes zero GL deletion/state calls
during old owner retirement. All replacement sentinels survive. Rebuilding only
GPU owners from the same CPU scene/player/clip reproduces both Q01 images exactly.
Evidence: H:/PAL4/artifacts/librw-context-loss-20261107/. Android HOST wiring now
compiles; real Android Surface loss, arbitrary partial initialization failure,
all remaining consumers and Apple builds still require independent verification.

## ES3.0 dialect and optional anisotropy (2026-11-07 follow-up)

Supersedes the earlier ES3.1 shader floor. Select GLSL ES300 for GLES3.0 and
retain ES310 for GLES3.1+, GLSL330 for desktop. No material, lighting, skin or
particle algorithm changes. PAL4's native HOST descriptor now defaults to ES3.0;
the factory still checks actual API/version before changing the loader.

initOpenGL and setFilterMode check GL_EXT_texture_filter_anisotropic before
using its query/texture enums. With no extension, report the actual
anisotropy limit 1 and keep ordinary filtering. Remove the duplicate unused
maxAnisotropy query/global. Mesa with that extension disabled exposed an actual
GL_INVALID_ENUM startup failure before this change; this was not a hypothetical
iOS workaround.

The HOST probe's es30 option requires the actual version to be ES3.0, checks the
ES300 declaration and runs real Q01 image/lifetime/context-loss contracts against
the unchanged SDL hardware golden. MESA_GLES_VERSION_OVERRIDE=3.0 forces the
version; MESA_EXTENSION_OVERRIDE=-GL_EXT_texture_filter_anisotropic plus
PAL4_EXPECT_NO_ANISOTROPY=1 verifies the optional-extension path. Evidence is in
H:/PAL4/artifacts/librw-es30-20261107/. Passing this does not establish iOS/macOS
builds or driver behavior; those still require Apple infrastructure.

## Missing prelight stream and generic attribute state (2026-11-07)

setupVertexInput now supplies the GL default (0,0,0,1) for ATTRIB_COLOR when the
geometry has no color descriptor. Generic attribute values are context state,
not VAO state; an enabled-array draw leaves the corresponding current value
unspecified. The shared skin shader reads in_color even for non-PRELIT models.
Original M01/M02 geometry flags0x77 omit that stream, so host/previous-mesh input
could tint or fade models and affect recreation comparisons. Initializing only
at device/frame start cannot protect mixed draws within one frame.

The real-resource monster contract poisons generic color before drawing all20
instances. Before this fix M01/0 deterministically changes image; afterwards it
must exactly match the unpolluted frame. The contract also destroys/recreates a
native context and requires exact images with retained CPU playback/distance
owners. Evidence, including one earlier intermittent recreation failure and the
deterministic before-fix poisoning capture, remains at
H:/PAL4/artifacts/librw-monsters-20261107/. This does not claim original EXE
alpha/transparency equivalence or production populated-scene acceptance.

## Strict GREATER alpha comparison (2026-11-07)

Append ALPHAGREATER=3 without renumbering ALWAYS=0/GREATEREQUAL=1/LESS=2.
GL3 alpha uniforms now carry lower/upper bounds plus a strict-lower flag;
DoAlphaTest also discards equality for GREATER. Both UBO and ordinary-uniform
CPU paths fill the same four values, retaining the 16-byte UBO alpha slot.
Runtime probes exercise the normal, non-UBO configuration; the optional UBO
configuration is not separately executed. The D3D mapping appends D3DCMP_GREATER;
this project's librw D3D backend is not built or claimed validated.

The PAL4 backend factory defaults to GREATER/ref0 from the original main-frame
capture. Bare LibrwDevice/upstream defaults remain unchanged. Historical image
fixtures explicitly use LibrwBackendOptions.original_alpha_test=false; this is
not the production default. Scene/effect custom pipelines still own their
specific cutoff/state and restore the inherited state afterwards. This change
does not claim all transparent draw ordering or world material parity.

96 controlled near/far depth samples previously failed14 times, all in the
missing strict branch; with the extension all96 pass. The independent hidden
system D3D9 oracle also passes96; see tools/d3d9_alpha_oracle/README.md and
H:/PAL4/artifacts/librw-alpha-20261107/. That oracle establishes API semantics,
not original-game frame equivalence. The captured original state provides the
PAL4-specific evidence; the sample fixture deliberately includes a nonopaque
unsampled texel to keep texture alpha active even at material alpha255.

Shader Makefile generation now removes CR before quoting source lines. With a
CRLF checkout the old sed recipe embedded raw CR inside C string literals and
failed compilation. Regenerated header_vs.inc/header_fs.inc accompany sources;
the failed build log is preserved in the artifact directory.

## Owned framebuffer retirement (2026-11-07)

GL3 camera-texture raster destruction evicts its FBO from the binding cache
before glDeleteFramebuffers. Deleting the currently bound FBO resets GL's binding
to zero; reusing its numeric name with the stale cache previously skipped the
new bind, causing GL1282 at the next real actor's target allocation. The controlled
101->103 sequence failed before this patch; 101/103/106/105 then rendered masks
consecutively. This does not change game algorithms or adopt external FBO ownership.
The call remains inside !isContextLost(), preserving stale-context cleanup rules.
Evidence: H:/PAL4/artifacts/librw-shadow-mask-20261107.


## PAL4 public rotation rounding (2026-11-07)

PAL4's runtime target privately defines LIBRW_PAL4_ROTATION_ROUNDING for base.cpp.
The existing public axis-angle builder uses a single rounded degree/radian factor
and rounded one-minus-cosine, with standard double sin/cos; coefficient layout and
matrix/frame algorithms remain librw's. Without the define upstream behavior stays
intact. This is not a private SDK algorithm replacement. The runtime also disables
FP contraction (strict FP on MSVC). SDK light snapshots and real shadow masks are
validated under H:/PAL4/artifacts/librw-shadow-light-20261107/; production actor
shadow projection/full original visual acceptance remain open.

## Optional frustum normalization policy (2026-11-07)

Camera::frustumNormalCallback optionally supplies normalization for the existing
four side-plane cross products in buildPlanes. Null retains upstream normalize.
No plane construction or sphere intersection algorithm is replaced. PAL4's device
adapter installs the previously authorized/verified rw_math::Normalize while its
engine is alive, restoring the preceding callback on retirement or failed setup.
The vendor library has no PAL4 dependency. This fixes one controlled tangent-point
classification difference caused by upstream sqrt versus the SDK approximation.

The independent oracle includes an actual frozen Q01 camera: 3600 classifications
match SDL and EGL in the recorded scope. Plane snapshots still expose signed-zero
and nonzero float-word differences; complete plane-bit/full visual equivalence is
not asserted. Evidence: H:/PAL4/artifacts/librw-frustum-20261107/.

## Extended camera rounding contracts (2026-11-07)

The private PAL4 target define LIBRW_PAL4_FRUSTUM_ROUNDING adjusts the existing
perspective view-window arithmetic to sequential corner evaluation. For parallel
projection the opposite side planes reuse the negated right/top normals instead
of independently rounding two equivalent cross products. The original perspective
and parallel functions (0x75A3A0/0x75AA40) were checked byte-for-byte against the
canonical PAL4.exe before this adaptation; no new camera implementation is added.
Without the define the upstream construction remains active.

Camera::frustumPointCallback optionally supplies the existing parallel corner
point transform. Null retains V3d::transformPoints. The PAL4 backend installs its
previously approved rw_math::TransformPoint (original active P4 SSE evaluation
order), and restores the preceding callback on engine retirement/failure just
like the normalization policy. The library remains independent of PAL4 headers.

The expanded oracle records 36 cameras / 32400 queries and complete LTM, corner
and plane bit snapshots. Compare tools reject incomplete snapshots and differing
matrix/corner words, while reporting signed-zero plane differences explicitly.
Evidence and final acceptance boundaries are recorded under
H:/PAL4/artifacts/librw-frustum-corners-20261107/.

Both SDL and EGL ES3 match all 32400 classifications and every LTM, corner and
plane word in this expanded fixture, including signed zeros. This supersedes
the earlier four-camera plane differences; it does not establish all-input
camera equivalence or original-game full-frame acceptance.

## GLES3 skin palette and host shader diagnostics (2026-11-07)

The Android API35 emulator reports only 256 vertex uniform vectors. The upstream
64 mat4 palette consumes all 256 before camera/material/light uniforms, causing
skinOpen to abort during startup. GLES3 now keeps all 64 affine matrices in a
3 KiB std140 Skin block. Components are copied as three rows, with no numerical
conversion. The shader reconstructs mat4 and uses the preceding matrix/vector
expressions; direct row-vector multiplication introduced small image differences
and was rejected. Desktop GL and pre-ES3 paths retain their original uniforms.

A 4 KiB mat4 block alone still fails on the old Android emulator translator,
which includes block members in this limit. The compact block fits that driver
and the GLES3 minimum. It does not reduce palette size, change weights, move
skinning to the CPU or replace any game/SDK algorithm. The UBO binding is restored
for every skin submission and skipped during deletion after context loss.

Shader::diagnosticCallback optionally reports compile/link logs before the existing
failure path; stderr output remains. Failed shader/program objects are deleted.
HOST adapters borrow a platform-neutral sink from HostGlContext, restoring its
predecessor when the engine lease retires. Android supplies logcat at composition;
the vendor library has no Android headers. Real negative compiler/linker contracts
and palette/retirement coverage live in tools/librw_host_probe; evidence is under
H:/PAL4/artifacts/librw-android-device-20261107/.

## Frame hierarchy allocation accounting (2026-11-07)

Frame::destroyHierarchy already recursively destructed plugins and freed every
node, but unlike Frame::destroy it omitted the matching numAllocated decrement.
Add the decrement after rwFree, without changing hierarchy ownership or traversal.
The real CPK native-stream contract checks eight resource counters before/after
16 main/shadow DFF loads, including the 134-frame 101 hierarchy. The initial
counter failure is preserved, not reclassified as a payload or actual heap leak.
Evidence: H:/PAL4/artifacts/librw-original-targets-20261107/dff-stream-retirement-final/.

## GL3 used-bone palette mapping (2026-11-07)

Original PAL4 DFFs contain up to 172 Skin/HAnim nodes but at most 62 used bones
per sampled geometry. The previous GL3 upload loop overflowed its 64-matrix CPU
array for a native streamed Clump. For skins over 64 nodes, keep source data intact,
map effective vertex indices to the source usedBones order, and upload that order
of matrices using the existing multiplication expressions. Smaller skins retain
direct indexing. Zero-weight indices are canonical zero; unused slots are identity.
Invalid/oversized palettes and Skin/HAnim count mismatch fail explicitly before
writing matrices. This is a GL3 format/palette adapter, not an SDK skinning rewrite.

The native DFF contract reads actual GPU VBO indices and active shader matrices
using a distinct synthetic pose per node. 564 skinned Atomics / 42292 effective
indices / 46548 matrix components pass. Existing 22 GL3 contracts, unchanged Q01
pixels, six RGB-exact original shadow stages, and Android GLES3 library compilation
pass. This does not validate native Clump production composition or original HAnim
numeric equivalence. See ports/runtime/NATIVE_DFF_RENDERING.md.

## Original BinMesh material-slot identity (2026-11-07)

Mesh now retains materialIndex from readMesh. MaterialList entries may alias the
same Material pointer; pointer lookup cannot recover the streamed slot. Allocation
initializes the index to -1; triangle/strip builders supply it; mesh-copy and
material-compaction paths preserve or remap it. writeMesh uses a valid retained
slot with matching pointer, falling back to the preceding pointer lookup only for
custom producers without valid identity. Invalid streamed material indices fail
before indexing the material table. All consumers must rebuild against this Mesh
layout; this fork does not promise upstream binary ABI compatibility.

NativeActorResource now builds a mesh-to-appearance map once from these indices,
retains original Atomic/BinMesh order, and supports aliased slots without per-frame
pointer searches. The controlled DFF streams slots [1,0] pointing to one Material;
read/write/read preserves them and actual GPU colors, independent visibility,
restoration and eight resource counters pass. This is format identity retention,
not a replacement SDK material algorithm or complete original-image acceptance.
Evidence: H:/PAL4/artifacts/librw-original-targets-20261107/material-slot-contract/.

## PAL4 FrameList matrix type policy (2026-11-07)

LIBRW_PAL4_FRAME_FLAGS keeps the existing public Matrix::optimize operation in
FrameList_::streamRead, using PAL4's 0.01 normal/orthogonal tolerance and 0.99
determinant gate. The reader publishes complete orthonormal type3 or zero;
partial type bits and serialized matflag do not become runtime types. Other
builds retain upstream behavior. This is a numeric classification policy at the
existing loader, not a replacement SDK FrameList/cache implementation.

An actual original Q01 comparison exposed 54 partial-type1 vs original-type0
differences. After this change, all3646 clip LTM types match the held original.
The native static-environment owner additionally consumes the separately
authorized portable numeric sphere transform for original SSE centers and
table-sqrt scale radii; librw retains object ownership and GPU drawing.
See ports/runtime/ENVIRONMENT_BOUNDS.md for public SDK goldens and scope limits.


## PAL4 HAnim quaternion interpolation (2026-11-08)

`LIBRW_PAL4_HANIM_SLERP` selects PAL4's observed short-arc sign convention,
weighted linear interpolation at cosine >=0.999, XYZ-then-real dot order,
licensed fdlibm acos through the scalar adapter, and reciprocal sine coefficient
reuse. This changes the existing public `slerp` consumer used by HAnim, with no
second game animation clock or private SDK implementation. Other librw builds
retain upstream behavior. Endpoints are evaluated normally: copying or
normalizing a key erases the observed Machine first-pose rounding.

The public matched-SDK callback reproduces all29 held original node operands.
The adjustment was selected against1885 time samples of those actual key pairs.
At that stage1800 controlled samples exposed180 remaining component differences
after licensed acos integration (previously376, upstream3277). The subsequent
licensed reduced-sine change below resolves that historical failure without tolerance.
The patch does not establish complete animation or original-frame equivalence.
See ports/runtime/ACTOR_NATIVE_POSE.md and the HAnim quaternion SDK contracts.


## PAL4 original-animation blending (2026-11-08)

AnimInterpolator::blend invokes the registered blend callback on compatible
initialized interpolators, retaining target animation, time and key headers.
HAnim registers its blend callback. Observed negative-dot source2 sign mutation
affects private interpolator payload, never immutable source CPK bytes.
The callback and ordinary interpolation share the same open-source slerp.

PAL4 links a separate scalar compatibility target with licensed newlib/fdlibm
acos and the previously accepted sqrt operand. Other librw builds retain
upstream slerp without that dependency. Failed direct-division/overload
experiments have been removed. See ports/runtime/ACTOR_NATIVE_POSE.md and
third_party/fdlibm/README.md for scope, license and evidence.

Public SDK vs librw C01/C02 forward/reverse: 5586 exact pose, hierarchy and
metadata records; production original-resource matrices also match. Synthetic
precision gaps remain recorded. Chapter event wiring, context-loss replay and
original GPU-frame equivalence are not established.

## HAnim reduced sine kernel (2026-11-08)

The PAL4 slerp path now uses the separately licensed newlib/fdlibm zero-tail
sine polynomial through rw_math::HAnimSin for its three sine operands. Public
SDK cache observations matched every angle word but exposed sine-dependent
scale differences at zero/half dot products. Generic double sin with float
narrowing did not reproduce that reduced polynomial. General Frame rotation
and non-PAL4 librw builds retain their existing trigonometric paths.

No proprietary SDK implementation is included. Upstream license, revision and
hash are in third_party/fdlibm/README.md. Current public SDK callback gates cover
24653 cases: all quaternion and translation components plus all16 applied matrix
words match exactly. C01/C02 bidirectional5586 records, shared playback1114008
matrix components/clock words and original world queues remain exact. These
are scoped tests, not proof for arbitrary input or first-chapter acceptance.
See ports/runtime/HANIM_REDUCED_SINE.md and its evidence manifest.


## Shared animation-event consumer (2026-11-08)

The PAL4 actor resource now exposes neutral select/set-time/add-time/blend/update
commands. Only the actual update command publishes HAnim/Frame matrices. The
shared ActorPlayback adapter consumes the returned matrix cache and library
clock; getters never manufacture library calls and paused updates emit none.
An exclusive producer lease prevents legacy frame/pose overrides on that resource.
This adapter reuses librw/public SDK operations, without copying a private SDK
SetCurrentTime implementation. Delta-rounded absolute time was established by
independent public API observations and a failed reset+requested-time control.

Five original101 actions, forward/backward full-time sweeps plus both blends:
1411 actual shared calls,698 matrix updates,92834 node records,1114008 matrix
components and all clock words exactly match the public SDK command executor.
This remains a production-resource/CPU-consumer contract. The chapter owners,
root/world event wiring, EGL restoration and original GPU-frame gate are pending.
See ports/runtime/ACTOR_ANIMATION_EVENTS.md. No UI migration is included.

## GLES Skin UBO explicit vectors (2026-11-08)

The GLES Skin block uses vec4[192] instead of mat3x4[64], constructing mat4
columns explicitly before the existing multiplication. Upload size remains3072
bytes; CPU HAnim and the non-UBO path are unchanged. Actual Android SwiftShader
4.0.0.1 otherwise leaves Y/Z untransformed in observed SkinVertex samples.
The final production APK restores the actual N01 kneeling pose.

The64-bone integer GPU oracle matches all256 binary32 words; an independently
cloned legacy expression reproduces128 wrong words on that Android renderer.
Mesa matches both expressions exactly for that oracle and has zero full-frame
RGBA change. Noninteger cross-driver values are not universally bit-identical.
The diagnostic clone adds a varying and is explicitly marked instrumented;
it never replaces the live game program. Anomalous divisor queries remain
unexplained and are not evidence of complete GL-state equality.

Rebuilt graphics regressions pass22/23; the historical117-pixel gate remains.
Switch syntax-only passes, without ELF/NRO or device acceptance. See
ports/runtime/SKIN_UBO_VECTORS.md for evidence and scope. No UI migration.

## Public Matrix::scale values and flags (2026-11-09)

The actual library implementation uses direct PRE vector scaling and POST
component scaling, preserving signed zeros instead of generic multiply/add-zero.
Scale type flags are zero even for unit scale; factors are copied before mutation
so input may alias matrix storage. REPLACE keeps its explicit diagonal.
Independent matching SDK public API tests cover75 cases: the prior code failed
65 flag cases and14 numeric cases. SDL and Android now match all975 words.
Four real CPK model resource-pose sequences match32 stages/1888 words per
SDL/EGL/Android provider. Existing same-provider shadow captures remain exact
for45 comparisons. No test-output correction or private SDK algorithm was added.
See ports/runtime/ACTOR_RESOURCE_POSE.md for evidence and integration limits.

## UV material playback ownership and incremental cycles (2026-11-09)

`UVAnim::get/setAnimation` expose material-owned interpolators through the public
library boundary. The adapter validates finite nonnegative input and a bounded
cycle count before updates. UV-only wrapping retains the incrementally rounded
float remainder via library interpolator calls; core HAnim behavior is unchanged.
The independent SDK oracle matches60,035 clock/matrix samples from five original
Q01 animations, including12,000 consecutive small steps each.

UV plugin destruction frees its two owned matrices. Material cloning creates
independent matrix storage and rebinds MatFX only for pointers into the source's
owned matrices; externally borrowed operands stay borrowed. Controlled clone
source-retirement and external-borrow tests pass. Existing clone clock-reset
semantics are unchanged and are not a full SDK clone-equivalence claim.

Real environment DFF loading scopes the original UV dictionary, with names checked
before streaming. Production simulation owns playback; draw only reads matrices.
See ports/runtime/UV_CLOCK_FIDELITY.md for evidence, failed historical image gates
and unverified integration boundaries. No UI migration or original DLL bundling.

## Optional Matrix::getRotation math callbacks (2026-11-13)

The public no-argument `Matrix::getRotation()` remains backed by `sqrtf` and
retains its pre-overload output. The optional overloads accept a float
square-root callback, or both square-root and inverse-square-root callbacks,
and reuse the same existing trace/dominant-axis branches. With only the square
root callback, the original division by `s` remains. When both callbacks are
provided, non-dominant quaternion components use the existing algebra expressed
as multiplication by `0.5f * inverseSqrt(radicand)`; the dominant component
still uses `s / 4.0f`. No production camera caller uses these overloads. They
exist to compare the licensed librw conversion with approved portable math
candidates in the standalone camera oracle; they do not implement or claim the
RenderWare SDK's private `RtQuatConvertFromMatrix`. On the real MC001
initial/final matrices, no-argument output and the explicit `sqrtf` callback
match the captured pre-overload result. The oracle's combined `rw_math::Sqrt`
and `rw_math::InvSqrt` candidate records quaternion words and exact SDK word
equality for the six controlled directions and the MC001 task result. Those
fixtures match; they do not establish equivalence for arbitrary matrices or
reproduce the SDK implementation. See
`../../ports/tools/camera_geometry_sdk_oracle/README.md` for the diagnostic
scope; `UPSTREAM.json` continues to describe pristine upstream files.

## Windows Vulkan driver registration

Configure librw with `LIBRW_PLATFORM=VULKAN` or the portable runtime with
`PAL4_LIBRW_PLATFORM=VULKAN`. The Windows composition layer supplies
`rw::EngineOpenParams` with device callbacks, raster callbacks, and the
`submission` callback and borrowed host context. The context must outlive the
engine and its resources. The composition layer owns native Vulkan device
creation, the SDL surface, frame acquisition, and presentation.

The default, Skin, and MatFX pipelines route portable CPU geometry through
the same synchronous Atomic callback, including Atomics submitted by World's
clumps. The callback receives the selected pipeline type. It consumes or
copies the librw-owned geometry, materials, transformations, and render
state while the host frame is active. Native instance data and geometry
missing CPU positions are rejected. Vulkan GPU upload and drawing, resource
retirement, and the portable game render services belong to the adapter.
Engine startup requires the callback and both dispatch tables.
