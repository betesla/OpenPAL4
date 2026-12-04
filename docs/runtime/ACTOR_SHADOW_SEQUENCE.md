# Owned original actor mask sequence

`ActorShadowMask` is a platform-free owner for an original shadow actor's GPU
instance, attached directional light, numeric camera, 64x64 primary mask and
32x32 downsample/effects surfaces. The non-stereo branch uses a 64x64 effects
surface and returns the primary image. Geometry user-data callbacks consume the
owner's actual CPU bindings and explicitly update its GPU instance.

The mask owner and helpers live in pal4_portable_actor_shadow_mask. It depends on
shared game policy and pure renderer interfaces, not GL, SDL, SDK, OS or librw
headers. Construction uses a supplied RenderBackend; subsequent calls hold the
RenderDevice supplied by that backend. Owned renderer/camera/texture interfaces
retain their engine leases, so the backend facade is not an accidental lifetime
owner. The HNT name view is shared, loaded once by the resource caller.

## Original sequence, not a duplicate implementation

ShadowCamera::RenderSequence adapts the unchanged CameraRenderPass::RenderScene
(original 5FCAF0). Its geometry runtime uses the actual librw camera/frame as in
previous SDK snapshot tests. ForAllAtomics dispatches the actual pre/post geometry
service; RenderSceneInternal draws the real RGB mask; stereo and effects consume
the owner's actual surfaces through the established device texture services.
The helper alone controls pre -> draw -> post -> downsample -> filter order and
optional stage branches. There is no parallel hand-written sequence algorithm.

The adapter's call-local role tags are mapped to these services. They are not
truncated native pointers, a second persistent memory image, or dummy native
camera/raster allocations. The device supplies the real serialized GPU pass
camera used by its verified texture/mask services. The numeric camera supplies
original positioning and clipping. World projection, fog and sector calls reject
in this mask-only adapter instead of returning success from unimplemented hooks.

Live IDA5FCAF0, prior camera/light functions and the degree conversion coefficient
match canonical I:/Games/original/PAL4.exe, SHA256
9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3.
No original EXE or IDB is modified.

## Ownership and failure behavior

Render accepts the actual sampled main pose, actual instance root and original
local/world spheres. It does not autonomously animate the shadow or synthesize
world bounds. First rendering initializes the original numeric camera; later
calls reuse it. Image returns only the successfully completed opaque surface.
No generated asset cache, disk mask cache or Python runtime preprocessing is used.

Failed partial surface allocation unwinds the real actor/light/frame/camera and
previous surfaces. Reentrant renders reject. A failed render poisons this owner,
hides any stale image and attempts the post-geometry cleanup when required;
cleanup errors are reported alongside the primary error. A new owner is needed
after failure/context loss. Device frame/target restoration remains with the
already tested lower mask and texture services.

## Tests and boundaries

The resource contracts use four real CPK models. Three complete owned frames per
model must match the preceding manual actual-light sequence byte-for-byte. The
non-stereo/unfiltered branch must match the manual primary image. The callback
trace separately proves original optional-stage order and actual camera pose.
Each of three surface allocation failures is injected after real native resources
have been created; light/frame counts must return to their preceding values.
An active-frame render failure must poison the owner and reject its image.
Native EGL also destroys the GL context, exercises failure, drops the backend
facade and checks final engine release and replacement-context texture survival.

Evidence root: H:/PAL4/artifacts/librw-shadow-sequence-20261107/.
The final integration-audit.json records completed tests, snapshots, image pairs,
absolute RGB differences and hashes. GPU tests remain serial, silent and offscreen;
SDK references use a hidden 800x600 window on the secondary 1600x900 display.

This is the ordinary mask/texture owner. It does not claim full CameraRenderObject
layout/resource lifecycle equivalence or GameResourceManager activation. Production
actor shadow guards remain until real game dispatch and original world ground
projection are bound. A new BOX/sector query would exceed the earlier line-query
compatibility permission; its proposed scope is recorded in the Android proposal,
with implementation awaiting the user's choice. UI remains excluded. Apple
validation is deferred; no Switch application build/deployment is performed.

Completed verification: all 21 standard cases pass; the affected SDL/EGL resource
case was recompiled and rerun after strengthening the stale-image test to first
produce a successful image and then force failure. Both reruns pass. Thirty-two
SDL/EGL mask comparisons and twelve independent D3D9 texture-stage comparisons
are exact. SDK camera (288 x 23 words) and light (288 x 34 words) snapshots remain
exact for both providers. Frozen Q01 production bytes are unchanged, with actual
original-PC RGB MAE 1.6097159722; full visual acceptance remains unproven.

Linux menu/new-game smoke and both app/probe dynamic dependency audits pass with
no Windows DLL dependency. Public header closure stays platform-free. Android
x86_64/ARM64 builds pass, including the new owner module. Forty selected Switch
sources pass syntax-only checks; no application ELF/NRO/deployment is claimed.
The BOX extension proposal is still pending a user answer at this verification.

2026-11-09 follow-up: the shared ground-projection adapter and librw public math
boundary now exist. Independent SDK pointer versus portable typed-view traces
are exact on Linux/Android for32 controlled cases and210 real-BSP callback replay
cases. This does not implement BOX search or activate a GPU projection pass.
See [SHADOW_PROJECTION.md](SHADOW_PROJECTION.md) for counters, failures and scope.

GPU follow-up: a guarded device sink now reuses librw's default Im3D shader.
Six of eight controlled SDK comparisons are byte exact; the two solid-plane
edge cases retain64 differing pixels each, so GPU acceptance remains open.
No actual BOX provider or chapter shadow activation was added. See the same
projection document for exact evidence and deferred Apple-device validation.

Owned-consumer follow-up: `ActorShadowMask::ProjectGround` now uses its private
camera and actual latest mask through unchanged `CameraRenderPass::Render`.
Four original CPK models each run six branch/GPU cases on SDL,EGL and Android;
SDL/EGL RGB8 images are24/24 RGBA exact, Android remains8/24 exact. Query-failure
poisoning/reentry and context retirement pass; the world query is still a required
external service and chapter activation stays guarded. See
[SHADOW_GROUND_OWNER.md](SHADOW_GROUND_OWNER.md).


2026-11-09 current follow-up: BOX permission is granted and the real BSP query
and projection numerical gates pass. Original actor owner to Q01 GPU now runs;
original retained93 vertices match all9 words on SDK/Linux/Android, six original
mask-stage RGB images match, SDL/EGL6/6 RGBA exact and Android0/6 remains failed.
Earlier pending-permission/absent-query statements above describe their dated
verification stages. Chapter activation remains guarded; see
[real-world integration](SHADOW_WORLD_INTEGRATION.md).
