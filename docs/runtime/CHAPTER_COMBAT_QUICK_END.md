# Chapter Combat quick end

`ChapterCombatQuickEnd` provides the Player candidate and event services for
`ChapterCombatRenderHooks`. Candidate tokens borrow the actual current Player
stage and select its first actor, as in the native stage iterator. The caller
must supply the real Player Fled lifecycle; this owner has no substitute for
it and does not trigger quick end on its own.

`ChapterCombatPlayerFled` supplies Player slot552 through the shared
`ActorManagerStateEvents::Fled` and the Player branch of
`CombatActorEventCallbacks::HandleFled`. It writes state6, dispatches the real
typed state and flee events, forwards property slot80, and dispatches result2
through the shared event bus. Monster Fled is a separate, currently unbound
branch and is explicitly rejected.

The mode-2 `quick_end` subscriber reuses `CombatStateReset::Advance`: for
phases 2 through 5 it validates the live SkillSystem, resets and cleans the
actual task queue, iterates the first Monster roster, applies the original
negative HP delta and invokes the supplied actual death lifecycle, then
synchronously dispatches `combat_over` with an `ObjectMemory` payload of 1.
The cursor is retired on exceptions. Event handlers and borrowed battle owners
must outlive this object. Unsupported queue reentry and missing model, stage,
SkillSystem or death services remain errors.

`quick_end_original_fixture.cpp` provides a destructive,
controlled contract for a separately started original encounter. It requires
real battle and Fled owners and is not connected to the ordinary battle driver.
The separate `player_fled_original_fixture.cpp` exercises the
Player Fled order on another fresh encounter. Both are destructive controlled
fixtures. The implementations and fixtures have passed strict syntax checks;
no original encounter run or application integration has been completed yet.
