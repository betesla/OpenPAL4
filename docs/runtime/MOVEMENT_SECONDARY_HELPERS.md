# Portable secondary movement helper adapter

2026-11-09. This connects the portable movement adapter to borrowed live Clumps.
The actual LocalFloat GOB producer, task owner and following-actor lifecycle are
still not connected. Type2 must remain rejected until those endpoints exist.

## Shared game logic and platform boundary

`MovementSecondaryHelpers` adapts the existing
`PalMovementSecondaryChild::{AddClump,RemoveClump,FindHighestCollision,
HasCollisionWithinHeight,UpdateActiveCollision,ClearActiveClump}`. It supplies
bounded ObjectMemory storage, typed helper callbacks and the real
`SceneObjectResource` frustum/collision queries. It does not implement another
highest-hit, switching-threshold or Enter/Leave algorithm. Original collection
insertion order is maintained by the shared game functions, independently of the
adapter's lookup tables.

Helper identity and Clump identity are nonzero logical game tokens, not truncated
host pointers. The same resource cannot acquire another Clump identity while
registered, and one Clump identity cannot refer to two registered resources.
The shared collision state's Atomic word is an owner-local opaque token mapped
to `(Clump identity, original Atomic index)`; `StoredAtomic` resolves it without
exposing a RenderWare or platform type. The triangle word remains the original
triangle index. A miss preserves Atomic/output fields and clears the triangle
according to the existing shared function.

Helpers and their resources are borrowed. Remove before destroying/replacing
the callback owner or resource; the collection must outlive its SceneMovement
binding. Destructor cleanup never invokes borrowed callbacks. Explicit
ClearActive calls Leave, whereas successful Remove clears the active identity
without Leave, including when another helper was removed. The APIs reject
reentrant operations so callbacks cannot invalidate an in-progress traversal.
Graphics suspension is not emulated by stale resource queries: the resource
lease's existing retirement/preparation gates remain authoritative.

`SceneMovement::BindSecondaryHelpers` supplies the collection to the actual
shared PalMovementAdapter runtime. Its secondary endpoint compares live helper
and static event-floor hits, with the existing native adapter's strict-height
selection (event wins equal height). Platform admission uses the shared height
check, updates select the shared helper and deactivating the secondary child
clears active. Returning to a higher primary floor uses the unchanged shared
child-selection algorithm. Bind/unbind requires a primary-child boundary.
Without a binding, the existing static geometry path remains available.

There is no game/platform rendering header in the new public interfaces. The
CPU-only public-header target includes these interfaces without renderer library
include paths and passes.

## Evidence

Root: `H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/`.

- `secondary-functions-ida.json` records the active IDA instructions/pseudocode
  at 429260, 429490, 4295C0 and 4297A0. These were reviewed as game callers, not
  blanket-excluded library code. Canonical byte comparison is recorded alongside
  it. This update reuses their existing shared implementations.
- `verified-secondary-2/` reruns 1,200 Q01 floor and 1,200 PALActor101 queries
  against actual SDK intersections, Linux librw GL3 and Android ES3 resources.
  All hit/triangle/Atomic/fraction/coordinate bytes remain identical to the prior
  verified query results. Android game PID 22788 was preserved.
- After each dataset, the portable helper contract builds two actual original
  DFF resources. It checks +40 translation/highest hit, original Atomic/triangle
  identity, deduplication, same-helper entry suppression, height rejection,
  Remove versus ClearActive, same-height insertion order, actual unvisited8452
  exclusion and fallback to another real resource. No collision/frustum result
  is substituted by a mock.
- That contract also binds the collection to SceneMovement and verifies actual
  platform child selection, same-ray position adjustment, moving the platform
  out of the ray, return to a controlled primary-floor fixture and final detach.
  The primary triangle is a diagnostic fixture, not an original scene claim.
- Five actual Switch production compilation commands pass syntax checks in
  `switch-secondary-syntax/`; no ELF/NRO is produced.
- `secondary-final-audit.json` binds these results to final source/binary hashes
  and the Android helper's ELF dependency audit (no Windows DLL). Rebuilt
  `chapter-secondary/` completes resource cleanup and produces the same five
  images as the previous build, with side-by-side/absolute RGB differences.
  The historical actor/composition comparison still fails at 117 pixels and
  the chapter executable returns failure; this is not a green chapter gate.

The first test compared intersections from rays with different endpoints and
failed on exact height words. That was an invalid expectation: interpolation
rounding depends on the ray. `verified-secondary/` retains the failure; the
final test independently queries the same endpoints and still requires exact
position words. No numeric tolerance was introduced. The initial missing-field
initializer build failure is also retained.

## Still required

SceneObjects currently rejects type2. It must reuse GobLocalFloat construction,
derived configuration selection, Attach/DetachMovementAdapter, helper touch
latch/trigger, inherited Machine tasks and UpdateMachineAndActor. Production
callbacks must come from that actual owner; tests' callback counters do not
stand in for it. Actor movement must update actual roots, grid and floor state,
with resource/graphics rollback and scene destruction ordered correctly.
The existing native producer at owner+0x2cc is the reference; NPC admission and
monster Grid obstacles are different consumers.

This component does not prove original same-frame image equivalence, full
chapter1, Switch device performance or ARM64/Apple runtime behavior. UI remains
outside this migration. Dynamic morph and non-finite inverse results remain unbound;
finite generic inverse now has a verified public-library numerical adaptation.
Stored multi-target resources now have an explicit actual-target0 query branch;
see [base-target validation](BASE_TARGET_CLUMP_COLLISION.md). This does not enable
the LocalFloat task runner or turn sign models into movement helpers.

The actor-following prerequisite now has an actual root-modelling axis/angle
query. It is independently verified against the SDK and does not synchronize
LTMs or alter resource state. See [root rotation query](ROOT_ROTATION_QUERY.md).
This removes that numeric blocker, not the real LocalFloat owner/task/touch
integration requirement above.

The subsequent [frame adapter](LOCAL_FLOAT_FRAME.md) now invokes the shared
GobLocalFloat following function over actual librw roots with mandatory game
services. It distinguishes Matrix-only writes from Frame notifications. Its
controlled SDK/resource fixture does not stand in for the real Machine producer
or full actor/bounds commits; the production type2 gate above remains open.
