# Canonical actor shadow resource binding

Follow-up: [actual secondary root ownership](SHADOW_SECONDARY_ROOT.md) connects
the mask's real Clump/light to original resource root events, preserving matrix
flags and separating borrowed skin uploads from root ownership.

2026-11-09. `pal4_portable_actor_shadow_binding` connects the actual portable
shadow owner to unchanged shared `GameResourceManager` policy. This is a tested
resource adapter. The default NPC creating owner now consumes it (see
[NPC shadow ownership](NPC_SHADOW_OWNER.md)); complete original-frame acceptance
still requires the remaining chapter phase and restoration work.

## Ownership and dispatch

`ActorShadowBinding` borrows the canonical resource state, actual pose/root
producer and real BSP lease. Its caller-issued shadow/light identities represent
the actual owned resources; no host pointer truncation or dummy SDK allocations
are used. Main resource word5 must already identify the loaded owner. Validate
empty borrowed slots before allocating; publish shadow/light words12/13 only
after real construction succeeds. The canonical state and backend factory must
outlive the binding. The pose callback returns a synchronous borrowed view and
must not advance animation or sample another pose.

- `Enable`: unchanged `RenderCamera`, including prior-camera cleanup, immediate
  initial mask and enable flag. Persistent Clump/root/light survive disable.
- `Update`: unchanged `UpdateAndRenderClump`, preserving loaded/mode/prior-visible
  gates and UV-before-mask ordering. The test UV list is controlled test data,
  not a claim that actor101 contains UVA.
- `Render`: unchanged `RenderClump2`, actual device sphere classification and
  actual `SceneWorldRenderer::QueryShadowGround` followed by shared projection.
- `Close`: explicit idle/current-context cleanup; idempotent after success.
  Reentry and failed-owner reuse reject. Partial allocations roll back. Normal
  context retirement must close owners first. Destruction after confirmed context
  abandonment returns still-owned borrowed slots; it does not restore GPU state.

Camera/rasters have a separate enable lifetime. The primary and independent
auxiliary cameras, primary64, downsample32 and effects32 surfaces belong to this
lifetime. Activation commits only after every candidate surface succeeds.
`RenderDevice::resourceChangesAllowed` keeps lifecycle checks platform-neutral.
The upper owner imports no GL/EGL/SDL/Switch types.

## Two timing/state corrections

Projection reads the latest canonical world sphere (words56..59), which can
change after the earlier mask update. `ProjectGround` refreshes only that target
for `UpdateFrustum`; it preserves the earlier camera orientation, clipping,
mask and pose. A mode0/far-target case verifies that it neither resamples nor
regenerates the mask and that the actual query follows the current target.

The initial Android reactivation test failed: primary64 was byte-identical,
filtered32 differed at15 RGB pixels by at most1. The old adapter incorrectly
borrowed the main scene camera for texture passes. Shared `CameraTexturePass`
uses that camera's far clip for reciprocal W, so main-camera changes leaked into
GLES filter rounding. A diagnostic restoration of the old main camera removed
the mismatch; this counterfactual is not the fix.

The fix owns an actual independent auxiliary library camera/frame, matching
original `CameraRenderObject::Initialize` (0x5fc820) and
`CameraResourceHelpers::Create` (0x5fd6f0). Live original PID71872/Q01 confirms
near=.05, far=10, viewWindow=(1,1). Both function bodies match the canonical EXE.
No guessed reciprocal or output correction is used. Library EndUpdate retains
current-camera/world cursors, so the backend restores those cursors across the
synchronous auxiliary pass. The main camera is not modified. The resource test's
manual sequence was corrected to use the auxiliary camera; earlier failed captures
are preserved, not replaced as an oracle.

## Evidence and limits

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-resource-binding-20261109/`.
Original function bodies/hashes, live auxiliary snapshot, failed first-stage
captures, the camera counterfactual and successful production runs are retained.
Comparisons include unscaled side-by-side and absolute RGB differences.

Standalone targets share actual CPK actor101/C01, original Q01 camera/spheres
and real BSP. They cover enable/re-enable, UV/update gates, reentry rejection,
five world projection cases, latest-target timing, disable/re-enable, explicit
close and partial allocation failure. Original main-camera state/cursors must
survive the auxiliary pass. Four-model resource tests cover101/103/106/105 and
Android context-loss/lease retirement separately.

Targets: `pal4_shadow_binding_contract` (SDL),
`pal4_librw_host_shadow_binding_contract` (native EGL),
`pal4_android_shadow_binding_contract` (standalone EXCLUDE target).
Arguments: `GAMEDATA ORIGINAL-world-fixture NEW-output`.

Default player/NPC creation, actual chapter UV ownership, original full-frame
camera-pass placement/order and checkpoint recreation with active shadows remain
separate integration gates. Existing admission guards remain. Cross-provider
Android versus desktop image differences, historical117-pixel and bind-pose gates
remain open. This work does not complete chapter1, Switch device validation,
Apple validation, a game package or UI migration.


## Completed verification snapshot

| Gate | Result |
| --- | --- |
| Canonical resource binding, SDL / native EGL / Android x86_64 | All pass |
| Initial versus reactivated primary/downsample/effects images | 3/3 exact per provider |
| SDL versus native EGL world images and mask | 6/6 RGBA exact |
| Prior SDL world captures versus corrected auxiliary path | 6/6 RGBA exact |
| SDL versus Android world images and mask | 0/6 exact; still failed |
| Four real model resource tests, SDL and Android | Pass |
| Android ARM64 syntax, binding/mask/camera/device/probe | 5 source files pass |
| Switch syntax, binding/mask/camera/device | 4 source files pass |
| Platform-free public headers | Compile pass |

Final directories are `sdl-final`, `egl-final`, `android-final`,
`sdl-resource-auxiliary-fixed` and `android-resource-final`. See
`final-audit.json`, `final-comparisons/comparison.json` and
`sdl-prior-world-comparison/comparison.json`. Android cross-provider image
failure is retained even though same-provider reactivation now passes exactly.


## Actual producer and canonical actor-prefix integration

2026-11-09 follow-up, evidence in
`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-current-owner-20261109/`.

The binding now also accepts the actual92-word resource prefix of a
`BaseObjectState`. `GameResourceFrameView` is a non-owning shared game view;
it does not reinterpret storage as a C++ manager, allocate a mirror, or copy
state into/out of an independent manager. Existing `GameResourceManager`
methods delegate to the same view. Five policy bodies (CleanupCamera,
RenderCamera, UpdateAndRenderClump, RenderClump, RenderClump2) are mechanically
identical to HEAD except whitespace/class qualification. Their original
function identities remain the earlier original EXE evidence; this comparison
only establishes that the view refactor did not change those game algorithms.
The existing monster `ActorResourceFrame` now consumes this canonical prefix
directly, removing its temporary manager/copy-back. Static-resource admission
remains in place until real UVA/shadow owners are wired into that path.

`ActorRenderer::BorrowCurrentPose` exposes a synchronous platform-free numeric
view of the actual built independent DFF resource: already-produced skin frames
and root modelling. It does not query an LTM, synchronize Frame caches, sample,
advance an interpolator, or allocate a checkpoint. The leased backend checks
its current context; implementations without this capability reject.
`MakeActorShadowPoseSource` retains the actual shared actor owner and obtains a
fresh view on every invocation instead of capturing a stale span. Mutations
invalidate prior borrowed frame views. The caller must serialize mutation and
consumption; this is not a cross-thread snapshot API.

The GPU binding test now uses a genuine `BaseObjectState` prefix and the actual
main renderer's pose source. In addition to the previous lifecycle/world cases,
it verifies that selection/set_time alone leave the produced frames unchanged,
update_matrices publishes the new actual frames, a matrix-only root event is
visible as modelling without LTM synchronization, and repeated reads preserve
complete actor state. A bound mask matches the independently invoked mask
sequence using those actual event outputs, byte for byte. Resource retention,
null sources, short resource prefixes and writes beyond the prefix are checked.
The shared PC render regression tests retain all original owning-manager cases
and add canonical actor-pointer/visibility/projection/update coverage.

Resource-frame policy is compiled once in
`pal4_portable_resource_frame_policy`; arena and shadow binding link it instead
of separately compiling the same Update/Render sources. UI and platform graphics
APIs remain outside this shared policy. These changes remove prerequisites for
actual NPC/player activation; they do not claim that their chapter dispatch or
full original frame order has already been connected.


2026-11-09 actual bounds follow-up: original source-Clump queries now consume
real geometry/Frames through shared game bounds policies. SDK/SDL/EGL/Android
match28 controlled cases and560 output words;16 initialized fields also match
the live original resource. Cached-versus-fresh query timing remains explicit.
See [actual resource bounds](ACTOR_RESOURCE_BOUNDS.md); default chapter shadow
activation and cached per-frame bounds updates remain separate integration work.

Persistent actors can now hand off a disabled, detached shadow/resource owner
to a new actual BSP without rebuilding its Clump/light or replaying transforms.
See [world handoff contract](ACTOR_WORLD_HANDOFF.md). This capability is verified
independently. The player roster/chapter loader now use it, and the two original
main-frame shadow regions are connected; see
[shadow frame phases](CHAPTER_SHADOW_PASSES.md) for original fog and complete-frame gaps.
# Shadow callback index reuse, 2026-11-11

The persistent shadow mask owner now constructs its callback address-to-user-data
index lazily and reuses it for both geometry flag passes. Its private actor's
atomic/user-data layout remains fixed; geometry flags and hook names remain live.
Each original callback, hook lookup, flag write and GPU flag update still runs
in order. Temporary callback string state is cleared on success and exception.
The standalone `UpdateActorShadowFlags` interface retains a fresh index per call.

An O2 CPU contract compared fresh and retained indices over 20 changing flag
frames, repeated geometry, hook names appended during the run, malformed
user-data, partial writes and retry. A private EGL Q01 world test compared a
fresh-index baseline with the retained-index production path using the same
resources/build environment: strict source, fixture, pose, projection counts,
mask and all five world-image checks passed with zero differing pixels. Evidence:
`H:/PAL4/artifacts/shadow-flags-cache-20261111/final-comparison/comparison.json`.
The baseline uses the current one-shot callback wrapper on every pass. HNT lookup
allocation-failure injection and Switch frame-time improvement remain unverified.
