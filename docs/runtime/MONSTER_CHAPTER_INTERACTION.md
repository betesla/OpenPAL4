# Chapter monster interaction services

`MonsterChapterInteraction` supplies the controller and script boundaries used
by `MonsterInteraction`, which already binds scene instance geometry, player
tokens, source configuration and `MonsterInteractionProcessor` (433EA0).
The chapter must keep all borrowed owners alive and call outside stack Tick.
Provide the original logical arena script path, a callback to
`StartChapterMonsterScript`, and real scene activation and movement-removal
owners. Missing callbacks are rejected at construction. Active stack module
lookup uses the same full path as the processor; the callback queues the CSB
through `MonsterSceneScripts` and does not run it inline. A false start result
reports a missing entry; an uncancellable external wait throws and preserves
the existing wait.
Cleanup after an exception is performed by `MonsterInteraction::Process`.

Native `monster_interaction_native.md` identifies controller +2DC busy, +24
distance, active record flag 0x40000000 and movement removal. Portable +24 is
`collision_radius`; +2DC reads the controller's original state image. Its
production dispatch/invincibility producers are not yet fully connected. The
logical path must match `PAL4-script:[world_scene]` and the script stack's
module naming. Activation and movement removal still require genuine scene
owners; no fallback is supplied. The original 433EA0 ownership classifier
reports `OWNERSHIP_REVIEW_REQUIRED`, so full original equivalence remains open.
The Linux `pal4_portable_monster_chapter_interaction_tests` target passes using
`MonsterSceneScripts`, a bounded CSB fixture and a real external stack wait.
It checks successful queueing, active-module lookup, absent function, refused
external cancellation and invalidation of the cancelled token. It does not
exercise player geometry or establish original PC equivalence. The module is
not yet wired into ChapterHost; `SceneMonsterRuntime` exposes no monster
active-record insertion or movement-unregistration operation. The similarly
named `SceneObjects` service is GOB-specific and cannot supply these owners.
