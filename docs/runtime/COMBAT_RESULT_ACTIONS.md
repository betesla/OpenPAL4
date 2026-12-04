# Combat result actions

`CombatWinActions` owns the shared queue's Win and LevelUp parent tasks. Win
uses the shared formation, preparation and message children. LevelUp uses
`CombatLevelUpActionFactory` and `LevelUpActionTask`: state 7 is sent through
the live `CombatActorActionEvents`, and the message child plays `z16`. A
Player already in state 7 or an inactive Combat system produces no LevelUp
task. The caller registers the returned task with the same battle queue and
uses `Discard` only before publication.

The result owner borrows the actor registry, queue, skill system, action
events, reaction and message services. Drain the queue before closing it.
Its formation and requested-model callbacks must address the live Player.

`CombatEndingLevelEffect` creates the original `EFF17` at `hook_ef_pos`
through `CombatActorEffectOwner` using the live actor image. Its temporary
token holds only the returned handle words; `Reset` invokes the original
`EffectHandle::ResetThunk` and does not stop the effect. The actor effect
owner remains responsible for attachment synchronization and teardown.

The HOST fixture's `PAL4_TEST_RESULT_ACTIONS` branch uses staged original
Player resources and the actual actor frame, battle queue and effect group. It
checks the selected victory action and RNG transition, LevelUp `z16` and its
state event, lease retirement, EFF17 playback after temporary handle reset,
and retirement by the real CombatEnd effect-group cleanup. This controlled
contract is independent of the natural battle driver.
The first original-resource HOST run completed Win `z14` in 207 frames and
LevelUp `z16` in 203 frames; both returned Player leases to the baseline of
five. That run stopped before EFF17 because the contract incorrectly assumed
the effect group was empty. Original EFF17 has no top-level StopEffectTask;
its `lz5` and `lz3` particle Showobj tasks have expected duration `-1`, so
the contract tracks the exact handle through CombatEnd instead of demanding
natural completion. Its rerun and the integrated Ending sequence remain pending.
