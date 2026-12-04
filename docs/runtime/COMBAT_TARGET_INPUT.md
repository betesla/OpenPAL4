# Portable Combat Target Input

`CombatTargetInputOwner` adapts the shared `CombatSystemStartRender`,
`RenderSystemFunctionDispatcher`, `CombatSystemRenderCallback`, and
`ActorManagerTargetSelectionController::FindClosestActor` algorithms to the
portable Combat owners.

The caller supplies normalized pointer coordinates and the active camera's
world ray. The owner scans the actual `CombatStageEntry` Monster list first and
the actual Player list only when no Monster is hit. Actor IDs remain
`CombatActorRegistry` tokens. Temporary iterators retain their registry actors,
hit records use local logical IDs, and `CombatSceneRender::IntersectActorLine`
resolves the ID to its private active `ActorRenderer`. No renderer or host
pointer is stored in `Actor` or sent through the script router. A successful
hover dispatches `show_monster_tips` with the logical actor ID.
`DispatchHover` returns the shared scan's iterator-release result, not a hit or
dispatch success flag; observers can inspect their synchronous router call or
`CurrentTipsActor()`.

Install requires a nonempty Player stage and the actual render-callback slot
owner. Close restores the callback captured at install and must run before the
slot owner or any borrowed Combat owner is retired. The caller remains
responsible for converting its pointer location to the active Combat camera
ray and for binding a real `show_monster_tips` consumer.

This owner covers pointer hover only. Portable command-dialog candidate
enumeration, selection visuals, keyboard selection, and cancellation do not yet
have bound platform owners. The ready tail is also incomplete: current
ChapterHost camera-follow data records listener vectors but no selected spatial
audio backend consumes them, so no portable owner claims to reset the actual
listener. This is not a successful full Combat Start binding.
