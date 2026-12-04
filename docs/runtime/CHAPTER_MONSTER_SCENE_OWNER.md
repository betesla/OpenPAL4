# Chapter monster scene owner

`ChapterMonsterSceneOwner` composes a staged `MonsterSceneRuntime` with its
actual package, collision mesh, navigation floor, orientation caches and grid
secondary-obstacle producer. The radius callback reads the published manager's
`+DC` field, initialized from the actor resource bounds. The runtime's random
source remains the one supplied by the host when it stages the runtime.

The caller supplies live pursuit services, the actual render world, and
identities from the host's shared identity domain. The forward line query is
bound internally to `WorldSegmentBlocked(render_world, from, to)`, the same
world-geometry boundary used by PlayerWalks/NpcWalks; callers cannot substitute
an empty query or wall.dff. The collision height is read per actor from +DC.
Those services, the package and its stream, the mesh, render world, and runtime
must outlive this owner.
Close the owner before closing the runtime or destroying any borrowed service;
failed construction leaves the runtime's actor set unpublished. `Close` may
throw if a traversal is active and leaves the owner available for retry.

The production component path applies MST `fields[0]` to object activity
`+1F0`. Original `4318A0` (`SetComponentMembers`) sets the event processor flag
at manager `+670` to one when the source has a behavior document, before loading
its first child. The portable component initializer preserves this flag in the
owned scheduler. Thus no extra `SetSchedulingEnabled(true)` call is needed for
these actors; the default-off standalone scheduler is a different construction
path. Original `437CF0` and `4317F0` still gate per-frame processing on activity,
pursuit and timing; processor enablement is not an activity flag. Storage
restore and later script activity changes remain separate caller responsibilities.
Construction is not proof of a playable chapter or original equivalence.

The radius callback reads `+DC` only when a movement action enters or updates,
after actor publication. Actor construction only stores the callback; it does
not invoke it. Explicit `Close` must occur outside traversal and before borrowed
services are destroyed. Destruction during traversal is a lifetime violation and
terminates because the callback graph cannot outlive this owner.

The host Release probe using original Steam M01/1 data checks all eight actors'
MST activity values, scheduler flag and processor image, including at least one
active actor. It also checks partial-construction rollback and normal close.
That ownership-only revision did not exercise scene restore, script changes or a gameplay frame.

The extended original-data test also collects real encounter IDs/names through
`MonsterCombatCollector` using this runtime-owned actor set. The untouched M01
records are already in name order; a separately labelled controlled reverse
permutation exercises source-handle versus actor-order mapping. Both retain the
same original records and must collect from the actual actor's source. Initial
empty `ArenaSkillState` traversal is tested through `MonsterSceneSkills`; this
does not establish nonempty retail skill creation. Linux and Android runs pass,
recorded in `H:/PAL4/artifacts/android-mainline-wave2/`.

## Pursuit service composition (2026-11-05)

`MonsterSceneGameplay` composes the real controlled-player view, interaction
processor, group action dispatcher, encounter collector, arena skill owner and
combat handoff on the same runtime actors. Create it before `CreateActors`, then
`Bind` after publication; `Unbind` before releasing actors. It rejects player /
monster identity aliases and callbacks after unbinding. It borrows script
and Combat state services; it does not supply a fallback battle or victory.

The original-resource test supplies this adapter to all eight M01 pursuit frames
and advances 120 frames at 1/60 seconds, then collects the actual encounter. The
unchanged and controlled reverse-permutation cases pass on Android x86_64.
External script contact, fade and battle entry deliberately throw in this test;
none was requested in these two seconds. It is a scene-component integration
contract, not ChapterHost M01 playthrough or PC-original movement equivalence.

This exposed a portable animation boundary error: original `669010` returns zero
when embedded animation +0C has no selected action. BaseObject motion continues
after that call. `ActorPlayback::Advance` now accepts that specific empty-action
return, preserving bind pose and not loading AMF; it still rejects a failed
interpolator with a selected action. Source evidence: `launch.exe.c` function
669010 and its ignored-return callers; focused playback regression covers the
empty-action case. No guessed idle action is selected to conceal the branch.
