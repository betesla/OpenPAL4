# Chapter Combat battle flow

`ChapterCombatBattleFlow` composes the live Monster Ready, AI decision and
action owners, Magic and Stunt domains, Player and Monster turn services, manager frame,
and action-end outcome listener over an already staged
`ChapterCombatBattleSession`. It borrows the original database, game RNG,
effect group, actor state services and the battle queue. AI log callbacks
must be supplied by the application.

The application owns the Player Ready callback and UI command handling. This
flow does not issue Player attacks or choose Player targets. The supported
Stunt domain currently accepts Monster Stunt 15001; unsupported selected
skill and flee branches fail explicitly rather than inventing an outcome.
The manager's ordinary per-frame dispatch uses the bound turn services;
effect synchronization, actor frames and effect advancement remain with the
battle session's caller.

Call `Close` before retiring the battle session or its borrowed dependencies.
It detaches frame and event consumers, clears the actual queue, closes the
Magic and Stunt domains. The actor-start factory owns the matching SkillExecution effect
binding until its services retire; flow validates that binding and borrows it.
The Magic AI routing has not yet completed original-asset runtime validation.
Player Ready and its UI subscriptions must also be retired before their
borrowed owners.

The HOST production composition restored original save slot 0 and reached a
natural M01 victory (three Player commands, RNG index 73), followed by the
actual Combat End owner. This fixture does not establish ordinary application
input, the Ending page or a return to the Scene.

The SDL `ChapterCombatLiveBattle` owns the battle, Player Ready, death and
roster-retirement owners and borrows the platform's actor visuals. The platform constructs it after
the roster exists and before `combat_prepare`; its shared console activity can
change owners only with both animation queues empty and outside dispatch.
The SDL factory wires Main/Action UI, Ending and render hooks around this
composition; the ordinary encounter and return remain subject to route testing.

The SDL platform constructs its shared actor visual owner after the real
Combat stage is created and the UI is shown, before the first Monster joins.
The cold console routes initial typed HP events to that owner immediately;
the later battle session binds its stats to the same owner. The opt-in HOST
`PAL4_TEST_EARLY_CONSOLE` contract covers JoinStage HP activity creation and
a subsequent typed battle event. A failed Start logs its original exception
and any world rollback exception separately; incomplete rollback still fails
the existing shutdown checks.

When Ending input completes after the frame's normal Combat update, the SDL
factory calls `ChapterApplicationStates::CompleteCombatFrame` after End has
returned. It runs the same `CombatSceneUpdate::CompleteFrame` result logic as
the normal update, without advancing Combat or UI again, and drains the Scene
result only after Combat dispatch ends. The application binds the real
`ChapterCombatEndServices` consumer for that handoff. The alternate Game Over
request still needs its application state consumer; this is not evidence of
an end-to-end Scene return until the ordinary application route is exercised.

The `pal4_chapter_application_states_contract` passes for both an outcome
reached during Combat update and an End completed after that update. The
frame-tail case verifies that the handoff neither advances Combat/UI again nor
accepts an unfinished or repeated completion. Its StopGame contract also
checks that a failed Combat stop retains the same live ScriptStack, application
state and Combat host for a successful retry. The fixture now constructs its
ScriptStack explicitly and compares bootstrap configuration with its actual
pre-call snapshot; it does not rely on state from another test.
