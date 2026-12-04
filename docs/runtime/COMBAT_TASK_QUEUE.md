# Portable Combat parent queue

`CombatTaskQueue` owns parent task registrations and uses shared
`ScriptTaskQueue` (5637C0/563920) for preparation, waiting, per-frame update,
successor transfer and deletion. It borrows a task domain, registered actor
identities and the actual `CombatSkillSystemOwner`; these owners must outlive
the queue. Task images remain owned and validated by the domain. Cleanup
retires unpublished successors before linked entries.

`AssignActorChild` uses the shared Player owned-slot algorithm for the second,
distinct action and retains the actor until replacement or cleanup. The actor
virtual480 path required when a same-identity unprocessed action replaces a
processed action binds the live `CombatActorActionEvents::EndAction` and
actor motion owner. The session clears the queue before unbinding that service.
Original Player virtual480 is 52BD70, not the 476 StartAction. The opt-in
`PAL4_COMBAT_IDENTITY_REPLACEMENT_TEST` original-resource fixture registers a
real Player attack followed by Wounded and verifies the EndAction event.

`CreateRepeatFollowup` invokes the owned CheckProtect template's shared
563C10 clone algorithm with the selected Player and the live stage ordering.
The returned unpublished task retains its source and selected target until it
is registered or discarded. StartAttack and PhysicalAttack virtual+12 return
zero in the original. Other task kinds remain unbound. The UI Main input's
repeat binding dispatches the original input-pointer record through the router
and runs the shared 57C840 lifecycle against this queue and PlayerReady state.
It must be explicitly bound to the live owners; the complete UI lifecycle still
requires the remaining Role, Ending and hint consumers.

`CombatAttackActions` binds this queue to the real command dispatcher and
shared CheckProtect factory/start algorithms. For Player against Monster the
original protection selector exits before enumeration; the first queued task
executes the actual StartAction event chain. Its successor is a real shared
StartAttack task. Its Face and Run children use shared GOM algorithms and the
actual Combat scene model's rotation, position, bounds and playback. The next
shared PhysicalAttack parent constructs its original 292-byte child, embedded
NormalAttack task and five in-place effect slots. Physical execution requires
the actual playback, animation effect, normal attack and skill owners through
`BindPhysicalServices`. Its synchronous typed AMF delivery uses the shared
message and normal-attack processors; completion checks the animation and all
five effect slots. The physical finish invokes the actor's trigger-14 skill
batch. Subscription and effect cleanup belongs to child destruction.

Physical continuation and EndAttack use the shared original transition and
JointAttack algorithms. The registered model owns the indexed stat counter;
the stage, formula catalog, RNG, state queries and action motion refresh must
come from their live owners. Wounded continuation and a JointAttack response
are required only if their respective branches execute, and reject missing
owners. EndAction uses the shared state/event/property-chain implementation.
The original-data actor-start contract passed manual target confirmation, both
task owners, approach movement, the explicit unbound Physical boundary,
typed joint records and death-event checks. Physical execution, damage and
continuation still require an integrated original-resource run.

`CombatModelBinding::PlayAction` provides the Monster-side shared action path
for reaction domains. It uses the attached model's clips, hand resources and
playback, with the original Monster missing-animation callback as a no-op. The
caller supplies the live SkillSystem touch. Monster Run and Physical use this
adapter; the original-resource playback assertion passed.

`CombatPhysicalServices` assembles the shared System memory, effect message
owner, per-task animation command owners, normal attack processor and live
state services. Construct it after AttackActions and its borrowed dependencies,
bind it before starting attacks, and clear the task queue before destroying it;
its destructor unbinds callbacks. Reaction tasks share `MessageActions()` and
the physical service's `OwnsEffectEvent()` for the same effect group. Call
`SyncAttachments()` before that group's `EffectPlayback::Advance` each frame.
The production composition and complete original-data AMF-to-reaction contract
remain to be run.

The opt-in `PAL4_COMBAT_PHYSICAL_TEST` StartOwner fixture assembles these
owners against the original M01 resources and checks the actual staged actor
readiness before attempting input. Its existing startup factory is controlled;
if that factory has not executed the real ready transitions the test reports
the boundary rather than altering actor state. The death continuation and
fully wired reaction domain are still required for complete coverage.
The original M01 request was run with this fixture: it stopped at the missing
ready transition, before AMF delivery or damage. The two original-resource UI
contracts passed independently in the same host build.
