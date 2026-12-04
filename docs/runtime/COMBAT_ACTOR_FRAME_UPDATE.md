# Combat actor elapsed update

`CombatActorFrameUpdate` reuses `ActorManagerUpdate::UpdateData` and
`ActorInstanceAnimation::Update`. Required stage visitors must own the real
stage iteration and reject mutation during callbacks. Each live model updates
its actual resource and shadow mask before advancing its own playback, then
updates child+524 bounds. Player stage and first-roster activity queues run
before the corresponding Monster work; the real task queue is last.

`CombatActorInstanceBounds` owns the 80-byte child record, initializes it
through shared `AtomicBoundingBoxBuilder` and the actual original renderer's
geometry, and uses the shared transformed-box/sphere update with the actual
root transform. The original-resource fixture compares the initialized bounds
and a changed root. Its source and the owner pass strict syntax checks only;
neither the fixture nor the full elapsed composition has run yet.

`CombatStageEntry::VisitPlayers` and `VisitMonsters` traverse the retained
stage entries directly and reject stage mutations during traversal. The
activity owners expose separate Player and Monster update calls for the
original ordering. `CombatActorFrameRuntime` binds these to the actual scene
renderer and requires the caller's live task and activity owners. Each render
slot owns its instance bounds; the World update check uses the bound stage
when this runtime is active. An actor lacking a bound renderer is rejected.

The battle driver still needs to construct this runtime with the actual owners
and advance it in place of its separate playback and task updates. The
existing batch diagnostic resource updater is not proof of original update
ordering. Neither the complete composition nor its rendering has run yet.
