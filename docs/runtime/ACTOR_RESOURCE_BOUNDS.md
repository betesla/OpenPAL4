# Actual source-Clump resource bounds

Follow-up: [canonical actor resource pose](ACTOR_RESOURCE_POSE.md) supplies the
shared cached position/rotation path and verifies actual root/cache flags.
The default NPC canonical root owner is now connected; player ownership and
default chapter shadow activation remain pending.

2026-11-09. `ActorRenderer::CalculateResourceBounds` supplies the original
mode0 clump-local and mode1 world boxes/spheres from the actual loaded source
Clump. Upper code sees only `ActorResourceBounds` numeric values. Legacy,
unbuilt and borrowed-shadow resources reject this capability. The leased
backend requires an idle current context.

## Source and ownership

`NativeActorResource` passes its actual original-prepend Atomic order and source
Clump root to the internal `librw/actor_bounds` adapter. Render-only skin nodes,
expanded diagnostic meshes and independently sampled CPU bind matrices are not
its inputs. The adapter calls unchanged shared
`GameResourceManager::CalculateBoundingBox` (original667A40), which supplies
local-box, world-box, world-sphere, local-sphere traversal order. Its Atomic
callbacks reuse `AtomicBoundingBoxBuilder::ProcessBoundingBox` (667B70) and
`AtomicPositionUpdater::ProcessBoundingSphere` (667C60). Full original bodies
were re-read in live IDA and matched against the canonical EXE bytes.

Only library/resource services live in the backend: source geometry's base
morph vertices, resolved Atomic sphere, actual getLTM, verified public inverse,
librw matrix multiplication/BBoxAddPoint, verified point transform and length.
The adapter maps call-local numeric roles to those actual objects. Its temporary
GameResourceManager is an output accumulator for the shared query, not an idle
actor mirror or a fabricated SDK allocation. No private library matrix/box or
sphere merge algorithm is added.

This deliberately synchronizes queried Frames through getLTM, matching the
original query. It does not select or advance animation. In contrast,
BorrowCurrentPose must remain a non-synchronizing read. The current native
renderer has no morph interpolator; this query consumes its actual resolved
base-morph geometry/sphere, like its existing collision path. It does not claim
new dynamic morph support.

The full query scans geometry vertices and belongs at resource initialization
or explicit recalculation. Do not insert it into each frame: the original
ActorInstance update transforms cached box corners and updates the cached sphere
through a separate shared path.

## Timing finding and rejected comparison

The first Android run compared a fresh animated/placed query against previously
stored original resource bounds and failed. Its captures remain in
`android-first`. Inspection of original CalculateBoundingBox, ActorInstance
Play/Update and resource transform policies shows different production times:
the original local sphere/box are initialized before animation and root events.
Rotation updates the Frame without necessarily refreshing the cached world
sphere. A current fresh world query is therefore not that saved resource field.

No tolerance or output correction was applied. A separate query at actual
Clump construction time now passes the original initialized local sphere's four
words. Both initialized boxes also match the live original saved values,
12 additional words, independently checked against matching SDK results.
Canonical test resource words52..55 now come from this actual loaded resource
query, not copied reference sphere inputs. The retained original world target
remains an explicitly observed fixture; this is not a claim of chapter event
or whole-frame equivalence.

## Independent verification

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-live-bounds-20261109/`.

- Four original CPK models101/103/106/105, seven identical root inputs each:
  identity, translation, orthogonal rotations, nonunit scale, shear, original
  Q01 root. Input bytes and exported original DFF hashes must agree.
- Matching SDK, SDL, native EGL and Android x86_64 produce identical local/world
  boxes and spheres:28 cases,560 uint32 output words per provider, exact.
- The matching SDK helper uses the same shared game policies with public SDK
  services under PC24. It is a separate Win32 validation executable, never a
  portable runtime dependency. Its hidden800x600 window uses the secondary
  1600x900 test-screen policy and does not initialize audio or take focus.
- Original live PID71872/Q01 read-only resource capture agrees at16 initialized
  words. Original field reads are stable across repeated reads; no input or
  frame advancement was sent to the held reference.
- The actual main pose/canonical-prefix/world GPU binding still passes after
  using the actual initialized local sphere. Same-provider image regressions
  and side-by-side/absolute-difference captures are recorded separately.

Targets:
`pal4_clump_resource_bounds_contract`,
`pal4_librw_host_clump_resource_bounds_contract`,
`pal4_android_clump_resource_bounds_contract` (EXCLUDE_FROM_ALL).
Arguments: `GAMEDATA NEW-output-directory [numeric-model]`.
The output contains original MODEL.dff, inputs.bin and output.bin.
`pal4_clump_resource_bounds_sdk ORIGINAL.dff inputs.bin output.bin` is the
matching-SDK oracle. The existing Android actor_bounds_contract CPU target
retains its prior name and behavior; it is a different test.

## Remaining actual owner wiring

Capture initial bounds at the real creating resource factory before its first
animation selection, then publish canonical resource fields and follow the
original FinalizeClumpLoad/root event order. Connect actual shadow construction,
UV schema, entry/leave enable/disable, resource-update-before-animation and
cached ActorInstance bounds updates. Preserve the separate player/NPC camera
pass placement, collection order and active-resource checkpoint/retirement.

The NPC entry callback currently records camera registration without a shadow
owner, so default chapter shadows are not claimed complete. This query supplies
its missing actual geometry/bounds source; it does not silently enable that
unfinished callback. No UI migration or game NRO/APK is performed.


Reproducible exact gate:
`python tools/portable/librw_gl3_probe/compare_clump_resource_bounds.py SDK-output.bin REFERENCE-input-directory CANDIDATE-directory NEW-report.json`.
It requires the identical original DFF and17-word input records, exactly20 output
words per input and exact word equality. It preserves existing reports. Six
self-tests cover equality, a one-word failure, truncation, mismatched matrix/DFF
inputs and evidence preservation. All12 real provider/model reports pass.
