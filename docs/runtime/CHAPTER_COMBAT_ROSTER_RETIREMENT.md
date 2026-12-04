# Combat roster retirement

`ChapterCombatRosterRetirement` snapshots the real Player and Monster roster
identities in that order. For each it invokes the shared 52DE40 effect cleanup
using the actor's supplied live effect image/runtime, clears the real manager
turn count at +832, and routes slot 576 to the existing Player or Monster stage
owner. Monster leave uses shared 5317A0 and sends `me_leave_stage` before
`me_leave_scene`; Player leave uses its shared stage lifecycle. Slot 24 is
forwarded to the supplied actor runtime, which must perform the original state
operation. The caller must retire queues and other actor borrowers first.

After all leave calls have drained the actual stage and scheduler, the overload
that receives `CombatActorEffectOwner` calls its `RetireAll` while the actor
models are still registered. The owner then calls `CombatStartOwner::RetireAfterLeave` to release the remaining model,
skill, scene and registry owners. Completed actor calls are not repeated after
a later failure, but a failure inside a single 52DE40 call can have partial
side effects and is not transactional. This host lifetime arrangement retains
both rosters until all leave calls finish; it does not claim the native
Player-manager destruction timing is identical.

The original M01 Start/UI contract passed with this path using its real roster,
scene, manager and actors, with an explicitly empty effect-tree/slot24 fixture.
Production must provide
each actor's real effect image and cleanup runtime, including reserve Players;
this module does not manufacture effect handles or implement CombatSystem+424
game-object cleanup. It also does not schedule victory or ending presentation.
The M01 Physical fixture now supplies its actual actor effect owner to the
retirement overload; this change is awaiting the shared build and resource run.

Original `+424` is the 400-byte ActorManager whose first 260 bytes are its
EffectSystem base; the portable `EffectPlayback::GroupToken` is a separate
logical handle. `CombatActorManagerIdentity` owns the 400-byte ObjectMemory
image, constructs the host-managed GameObject fields, binds the actual effect
group and publishes that identity at +424. This is not the complete 53CB20
constructor: manager subscriptions and the screen-effect catalog have separate
owners. The prepare owner can bind this image for its +384/+388 effect handle.
Close the manager's event owners and drain the effect group before retiring the
identity. The native GameObject deinitialization resets the screen-effect
catalog before disabling the effect group. The portable catalog and event
owners must be composed with their actual consumers; clearing the playback
group alone is not a complete `+424` teardown.
`CombatManagerPreviewEvents` provides `ae_fleed`/EFF6,
`me_join_stage`/EFF7, `ae_critical_attack`/EFF3 and `ae_fend_offed`/EFF4
consumers using shared preview algorithms and live actor
models. It requires a stable published +424 owner and must close before its
router, stats actors and effect group. The original-resource EFF6 fixture is
provided for direct checks. The M01 Physical fixture now constructs the real
manager identity and subscribes the preview owner; its resource run reached a
natural critical-attack EFF3 event and stopped because DynamicStripObject is
not yet bound.
`CombatManagerControlEvents` adds the UI-control start and close consumers,
using the live +392 effect handle and original CA15..CA18 selection. Its
original-resource helper is also awaiting integration and execution. The
existing `CombatPrepareEventOwner` supplies the prepare consumer; the original
`combat_start` callback is a RET. `CombatManagerOverEvents` handles the
type-one combat-over CA47 effect using a live ObjectMemory payload; its producer
and original-resource run remain open. Protect-action remains open.

The SDL `ChapterCombatSystemEnd` invokes shared 575ED0 with the actual target
controller, attack queue, roster retirement, console and configuration-tail
owners. The typed owner composition closes the initialized screen catalog,
clears the real effect group and actor effects, and closes the real input
provider before checking the saved render callback. `ChapterCombatEndBorrowers`
closes the stage-bound target subscriptions, actual miss/death task domains, reaction owner, preview subscriptions
and actor stats provider after the queue is cleared and before roster retirement.
The original-fixture `CombatEndOriginalServices` constructs the actual SDL
pointer hook, target input and CEGUI actor-activity-backed console queue. It
requires the Start-bound renderer to own the same world, camera and all staged
actors, and checks that installing input saves the actual callback at +428.
The current Physical Start fixture still uses its separate WorldModels owner,
so it cannot yet satisfy this renderer requirement or invoke the End fixture.
After the original
target reset, the host also releases the selector's actor lease. The enclosing update/console owners must
outlive the current frame: phase 6 continues using them after a timed ending
callback returns. This SDL end composition has passed syntax checking only.
