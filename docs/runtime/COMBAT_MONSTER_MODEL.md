# Combat monster model

`CombatMonsterModel` owns independent copies of the source monster properties
and a binding to the shared `CombatModelPool`. Original PALActor resources,
decoded textures and `ActorPlayback` are owned only by the checked-out pool
child; `Model()` and `Playback()` borrow that same child and reject access
before refresh. See [model binding](COMBAT_MODEL_BINDING.md).
The native `ActorManagerCombatActor::CopyFrom` copies its base record to +4 and
+340. These typed snapshots are independent copies, not execution of that
shared function or a byte-for-byte actor image. The actual roster registers
the owner before binding its model; rebuilding statistics still requires real skill services.
`BindStats` now owns [live properties and health status](COMBAT_LIVE_STATS.md)
converted from the original source schema, with synchronous typed event
callbacks. `JoinStageAndScene` calls shared original531720: restore HP/MP from
maximum properties, refresh model, then send stage and scene join events.
All three external services are mandatory. Original52CFD0 first cleans skills
and rebuilds stats; the current bounded implementation handles empty skill
execution, while production event routing remains unbound. Calling the join
step alone does not implement complete Combat entry.

The model also retains the original permanent-passive selection from the five
Monster action IDs. `MonsterPassiveSkills` uses the shared `0x4DE590` processor
and the original Stunt, Magic and Skill tables: Stunt has lookup priority and
only `EXIST_TIME == -1` is selected. For M01, 2500 has five zero IDs; 2501 has
15001, whose Stunt points to Skill 17057 with `EXIST_TIME == 0`, so neither
selects a permanent passive. These IDs are selection results, not owned active
skill contexts and not execution. `Skills()` owns timed and permanent adopted
contexts; `CleanupSkills` removes them in original list order with mandatory
synchronous removal callbacks, then rejects unbound nonempty passive execution.
`RebuildStats` requires successful cleanup, replaces the owned damage property,
and runs the shared `0x531450` value sequence. It rejects nonempty skill
execution. `JoinStageAndScene` requires a successful rebuild. The portable
property state currently covers the first 61 of the original 84 words; other
fields, actual skill application and player entry remain unbound. Ownership
classifier marks `0x4DE590` review required; the native
cleanup review records the game-specific call and table evidence.

Formation slots 0 through 5 use the original six descriptors documented in
`native/renderware/combat_actor_model_owner_native.cpp`; slot 6 is deferred and
has no supported fixed position. Resource selection follows the native model
name (`MA_MODEL`) and original DFF textures. Nonempty `MA_TEXTURE` is rejected
because its application to this native path is not established.
The original-data test checks M01 2500/2501, model/texture loading, source
maximum HP, bind-pose sampling, invalid IDs/slots and scoped destruction.
The linked original-resource test now passes on Linux and Android; results
are in `H:/PAL4/artifacts/android-mainline-wave2/host-collision-model-results.json`
and `android-collision-model-results.json`. Neither run enters Combat state 3.

The 2026-11-05 extension checks source current HP=0 for M01 IDs2500/2501,
then empty-list cleanup and the shared value rebuild precede the original join
step, which restores HP70/30 and maximum MP before model/stage/scene callbacks.
The callbacks are test fixtures; production routing and full actor entry remain
unbound.
