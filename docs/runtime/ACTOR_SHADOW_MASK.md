# Original actor shadow resource and mask stage through librw

The later actual-original comparison found and fixed an actor triangle-stream
winding decoder error. All six 101 mask/downsample/filter images now match the
actual original RGB for one frozen camera/root/C01 input, without supplying an
original mask or original node matrices. This is not production owner/world
projection or full animation acceptance. See
[original shadow comparison](ORIGINAL_SHADOW_COMPARISON.md) for current evidence.

## Implemented boundary (2026-11-07)

`ArenaSource::ReadOriginalShadowActorResource` reads the real `_shadow.dff` and
textures directly from original CPK resources. It does not run main-clump
texture/geometry preparation. Texture sampler words are retained in the DFF
material parser; shadow loading preserves six RW filter modes and equal U/V
WRAP or CLAMP addressing. Unsupported addressing is rejected. Texture lookup
follows geometry-material stream order and keeps the first dictionary entry,
matching librw Texture::streamRead's refCount rule. Main preparation remains
linear and independent. The original native dictionaries were separately
owned; the portable resource values/GPU textures are separately owned too.

The GL actor renderer now shares `pal4_librw_texture` with scene/effect texture
upload instead of maintaining a second linear-only uploader. Actual images,
RGBA storage, samplers and mip generation still go through librw.

Main and shadow HAnim node counts must not be mistaken for identical frame
indices. The first implementation rejected a real resource because of that
false assumption (preserved logs). Original NativeAnimatedActorAsset binds the
shadow skin to the main hierarchy with RpSkinAtomicSetHAnimHierarchy. The parser
now receives that explicit main mapping and stores a numeric main bind-pose
snapshot separately in Actor::borrowed_skin_bind_frames. The shadow's own frame
tree and Atomic frame metadata remain intact. Renderer palette validation and
SetFrames use the borrowed pose count. CPU SkinActorFrames accepts that same
count; autonomous shadow clip/blend sampling rejects instead of animating the
wrong tree. Legacy P4AR serialization and ordinary actors do not gain an implied
borrowed hierarchy. The resource parser/renderer never invent or truncate bone
indices or cast a host pointer to a 32-bit identity.

## Mask drawing

`RenderDevice::renderShadowMask(target,actor,camera,error)` is platform-free.
The caller supplies prepared shadow geometry flags and the real main pose.
The backend invokes the unchanged shared CameraSceneFrame::RenderInternal /
DrawQuad (original 5FD880/5FD900): clear opaque-storage RGB to white, render the
clump, then draw the inverse-destination-color quad. The adapter provides real
librw camera/rasters and Im2D. Live decompilation is recorded under
H:/PAL4/artifacts/librw-shadow-mask-20261107/original-camera-scene-functions.json.

Only the ordinary opaque RGB mask branch is exposed; RGBA is rejected because
its alpha/inversion semantics differ from original XRGB storage. Foreign,
active-frame and pending-frame calls reject before drawing. The caller's target,
dimensions, camera pose/projection/clip and cached renderer state are restored.
A throwing actor unwinds BeginUpdate before restoring the caller; retry is
checked against the preceding successful image. It never swaps the window.
The additive blend-equation scope formerly private to effects is now shared by
effect, texture-copy and mask passes, preserving an external renderer's equation.

## Resource retirement correction

The real sequence 101 release -> 103 target allocation reproduced GL error1282.
There was no pending error before allocation. librw's camera-texture destructor
deleted a bound FBO without retiring its binding cache. GL resets the binding to
zero and can reuse that name, while the stale cache can skip the new bind.
The GL3 destructor now calls evictFramebuffer before deleting the owned FBO.
Lost-context cleanup still makes no GL calls. Failed phase logs and the fixed
four-resource sequence are retained in the evidence directory; no catch/retry
or error-clearing workaround hides the failed allocation.

## Validation scope and remaining integration

The real-CPK test loads 101/103/106/105, uploads separate shadow resources, feeds
actual main bind matrices, draws a 64x64 mask, then reuses the already verified
64-to32 downsample and two ping-pong passes. Its explicit front orthographic
camera is a controlled test input, not a replacement game camera algorithm.
The fixture now executes original HNT-sensitive pre/draw/post callbacks and
submits real GPU geometry flags for three repeated cycles; see
[shadow atomic flags](SHADOW_ATOMIC_FLAGS.md). It checks nonempty masks,
pose count, texture filtering, owner retirement/reuse, active/pending/RGBA
rejection, camera/dimension/equation restoration and exception/retry behavior.
CPU actor tests include a shadow with one local frame borrowing a three-frame
main palette, proving that these spaces cannot be silently conflated.

SDL/EGL comparison images always include an absolute RGB difference, with no
registration. Exact agreement between the two GL context providers is not
original-game silhouette acceptance. Previous SDK masks used different camera,
pose and time and must not be relabeled as references for this test.

Production integration still requires the original light/camera resource owner,
production dispatch of the available HNT-sensitive callbacks and GPU updates,
main animation frame/lifecycle dispatch, then existing collision/sector ground
projection and same-input original mask/full-frame comparison. The existing
ActorResourceFrame shadow rejection stays until these services are bound; it
must not be deleted merely because the lower GPU mask stage now works. UI stays
with its separate task. Apple checks remain deferred without an Apple environment.

Evidence: H:/PAL4/artifacts/librw-shadow-mask-20261107/integration-audit.json.
The standard GL runner includes shadow-resource (20 cases with chapter baseline).


## Final verification evidence

Canonical original input is I:/Games/original/PAL4.exe, SHA256
9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3.
It matches the IDA input hash and live function bytes at 5FD880, 5FD900,
669700 and 4427C0. The database's recorded I:/Games/PAL4_game/launch.exe path
currently holds a different full-file hash (c0a874...); the evidence records both
identities and does not silently equate them. No EXE or IDB was modified.

All 20 graphics contracts, borrowed-pose/original-actor CPU contracts and the
shared CameraSceneFrame contract pass. Eight real-resource SDL/EGL primary and
filtered mask images are byte-exact. The 12 independent D3D9 texture-stage images
remain byte-exact. Ordinary frozen Q01 production images are unchanged from the
previous original-state-justified baseline; full RGB MAE against actual original
PC remains 1.6097159722. Side-by-side and absolute RGB differences accompany both
controlled mask and actual PC scene comparisons, without registration.

Linux menu/new-game smoke, public header dependency closure and dynamic dependency
audit pass. Android x86_64 and ARM64 compile successfully. Twenty-six Switch
sources pass real devkitA64 syntax-only checks; no application ELF/NRO or deployment
was performed. Actual mobile/device and original shadow silhouette acceptance
remain open. The authoritative manifest is integration-audit.json in the directory
above, including exact source hashes and failed-then-fixed diagnostic logs.

Current callback/GPU capability and its remaining production boundary are documented
in [shadow atomic flags](SHADOW_ATOMIC_FLAGS.md). The 20-case results above describe
the preceding mask stage; the current runner has 21 cases with the chapter baseline.

The original numeric camera adapter is now available and feeds additional real-CPK
mask tests; see [shadow camera](SHADOW_CAMERA.md). Production sunlight ownership,
full camera resource dispatch and ground projection remain unbound.

The renderer now supplies an actual shared GPU root and attached directional light
for additional light-camera mask tests; see [shadow light](SHADOW_LIGHT.md). Complete
game activation and ground projection remain separate production requirements.

The ordinary mask/texture resources now have a platform-free owner driven by
the original RenderScene helper; see [owned shadow sequence](ACTOR_SHADOW_SEQUENCE.md).
Full CameraRenderObject/GameResourceManager activation and ground projection
remain separate integration requirements.
