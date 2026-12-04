# Native Atomic frustum callback ownership

2026-11-09: production NPC and GOB resources bind/reset shared game plugin8452
through their actual librw actor owner. This completes rendering and graphics
checkpoint wiring, not the movement collision consumer or chapter1.

## Architecture

`librw/atomic_frustum.{h,cpp}` owns authoritative state for actual native Atomics
in loaded/prepend order. It reuses `RwPlugin8452` through bounded role/index
field views, without narrowing pointers or duplicating the game algorithm.
This is an explicit backend game-plugin phase, not a raw `rw::Atomic::renderCB`
installation or registration of the original12-byte x86 plugin layout.

Actual per-Atomic submission executes8452, then8450 appearance and8449 queue
submission. Outside classification still continues the saved chain. Unbound
resources keep the direct appearance path without extra dispatch. Classification
uses the actual local sphere, lazy original-source Frame LTM, existing compatible
point transform and librw's actual current-camera sphere test. Center transforms;
radius does not scale. No camera/unvisited Atomics preserve cached classification.
Queries see classification before the lower continuation executes.

SceneNpcs/GOB entry/reset now forward to actual resources; LeasedActor forwards
binding and query. `SceneNpcs::FrustumCollisionAllowed` reads this same owner,
rejecting absent/retired graphics. It is not a render_bound-derived mirror.

## Lifetime and supported geometry

Checkpoint callback identities are portable semantic roles:0 no saved callback,
1 existing8450/8449 chain,2 shared8452 wrapper. They are not process addresses.
Reset clears active/classification but retains saved identity. Ordinary game-owner
destruction resets controlled state. Graphics retirement/abandonment preserves it
without replaying game reset, and aborted prepared candidates do not reset imported
state. Restore validates count, roles, saved chain and classification before mutation.
Binding/restore during dispatch is rejected; exception cleanup releases borrowed
matrix/continuation/camera references. Wrapper count is maintained on state writes.

librw has no original Atomic morph interpolator. Its current native producer
renders base target0, independently of HAnim, and never requests Atomic morph
interpolation/sphere resynchronization. Stored extra targets are allowed; an
absent base target is rejected before binding/restore changes state. Dynamic
morph interpolation is not implemented.

The earlier exactly-one-target restriction was incorrect and blocked real Q01
resources (entrance models, signs and item101 store31/47/71 targets). Read-only
original observations of19 actual multi-target Atomics show start=end=0,
position=0, sphere-resync bit clear, and cached local sphere exactly equal to
target0. Their flags are0 or1; the adapter's0 represents the relevant clear
bit2, not a claim that every original flag word is0. The matching production
CPK replay checks27 native local spheres across18 objects against the original.
See [base-target regression](BASE_TARGET_FRUSTUM.md).

## Tests and observability

Evidence root: `H:/PAL4/artifacts/librw-original-targets-20261107/native-frustum-20261109/`.
The separate original-instruction oracle has6,010 exact records; see
[original observations](ATOMIC_8452_OBSERVATIONS.md). Native tests use real librw
objects/cameras, without claiming whole-frame PC equivalence or complete SDK
sphere-test equivalence.

- Native contract: outside continuation, unchanged-radius counterexample,
  no-camera/unvisited cache, query timing, bind/reset, exact/invalid restore,
  reentrant rejection, exception cleanup and empty Clump.
- Actor GPU contract:131 callbacks/1,572 source-LTM words, per-Atomic materials,
  bound/unbound identical pixels and exact graphics retirement.
- N01/Q01: actual NPC entry/leave/motion, cached-state/query agreement, failed
  restore/retry, hidden resume and exact restored image.
- Formal ChapterHost: original CSB new game/movie tokens, actual player/NPC/GOB
  owners, graphics retirement/failure/retry with image and CPU identity.
- Android: installed/readback-verified APK, actual new-game dialogue1..4, EGL
  recreation and actual native checkpoint metadata via `DEBUG_POSE` arena_frustum.
  The report uses existing checkpoints without extra matrix sampling.

At pause, DEBUG_POSE needs a real next render boundary; explicitly journal STEP1
and resume collection with the original pose journal. CPU snapshot/next GPU frame
is diagnostic, not same-simulation-frame proof. Redraw-only scheduling remains open.

Retain earlier failures: actor integration caught missing LeasedActor forwarding,
then passed after repair. librw retains currentCamera after endUpdate; the no-camera
fixture now explicitly sets/restores null. Stale Android previous-process dialogue
was rejected; acceptance uses fresh DEBUG_STATUS, live N01 and observed dialogue1
before confirming. Observer timeout never authorizes restart or input replay.

## Open gates

The actual LocalFloat producer's PalMovementSecondaryChild registration/lifecycle
and monster entry binding remain unwired. The portable collection and
SceneMovement consumer adapter now pass real-resource component checks; see
[secondary movement boundary](MOVEMENT_SECONDARY_HELPERS.md). They are not yet
bound by the production type2 owner. Monster Grid obstacles are a different consumer.
Call-site review confirms the native secondary-helper producer is LocalFloat
(`GobLocalFloat::AttachMovementAdapter`, helper at owner+0x2cc), through
`NativeGobLocalFloatRuntime::AttachMovementHelper`. The current portable GOB
movement dispatcher rejects type2, and SceneMovement's new helper binding has no
production LocalFloat producer yet. An NPC admission method alone is not this producer.
The required integration must carry real helper threshold/Enter/Leave, live
Clump collision, adapter selection and detach semantics together; do not attach
NPCs to that list or substitute Grid obstacles to bypass the missing lifecycle.
The live original Clump line-query prerequisite is now wired through actual librw
resources and verified with 2,400 SDK/Linux/Android records. See
[query boundary and limitations](ORIGINAL_CLUMP_COLLISION.md). This does not close
the LocalFloat registration/consumer/lifecycle gate above.
Shadow secondary Clump/light, attached effects, nonempty-monster gameplay, aligned
original camera/animation/particle clocks, original whole-frame acceptance and the
historical117-pixel gate, full chapter1 and hardware targets remain open. No UI
migration or NRO build in this change. Apple validation is deferred until hardware
and build environment are available.
