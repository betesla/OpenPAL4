# Chapter Combat Start preparation

`ChapterCombatStartPreparation` executes the beginning of 5756D0 using the
borrowed ActorManager task sequence and its real task runtime. It obtains the
SkillSystem, resets task flags, erases owned tasks, then initializes the shared
System request fields. Its cold and inactive queries read the same mapped
System image used by frame and MatFX owners. The focused standalone test uses
two live tasks to verify ordering and shared field updates.

This is not a complete Start platform or readiness signal. A production caller
must pass the actual ActorManager queue; the current portable application has
not wired one here. `CombatStartOwner` now creates its one
`CombatSystemManagerEvents` before world loading; when supplied the canonical
System owner it publishes the manager identity through +396. Its `Reset`
touches the SkillSystem and clears the live scheduled-object vector while
preserving the owner and subscriptions. A stage is attached after world load
and detached on retirement, so another stage can use the same manager. The
manager's typed actor array remains accessed through its AoE/runtime methods;
its complete original 128-byte image and all 13 event handlers are not yet
implemented. `ChapterCombatTimedEvents` provides the +412 reset owner, while
the application still needs the actual +416 game stats and console animation
queue. Game manager, UI, world and ready dependencies remain to be composed
before the normal application may bind the Combat state.

`ChapterCombatStartServices` is the Start service composition for these owners.
Construct it with the actual task queue, cold owner, timed events, stats and
application services; construct `CombatStartReadyOwner` using it, then
`CombatStartOwner`, and bind `start.ManagerEvents()` with `BindManager` before
binding ready and exposing Start. `CollectionsBound()` checks that all three
published member slots still match. The shared 5756D0 collection algorithm
then releases timed callbacks, resets CombatPrize statistics, and resets the
actual scheduler in that order. Unbind the manager before destroying Start.
The remaining UI, console, roster and world operations are delegated to the
required application services; this composition alone is not a full Combat
runtime or a readiness assertion for those services.
