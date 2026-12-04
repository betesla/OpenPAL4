# SDL Combat UI and Scene handoff

`sdl_game/ChapterCombatUpdatePlatform` implements the existing
`IChapterCombatUpdatePlatform` with the actual borrowed `Ui` session and
`ChapterUiFrameManager`. Its `SceneUpdateHost()` returns the existing
`ChapterCombatUpdateHost`, which verifies normalized CombatResult against the
actual System result and defers Scene entry until the application Update exits.
It does not introduce another result store or directly call Scene.Enter.

UI update advances the real +416 timer and CEGUI time once. The application's
`ChapterCombatFactory::Tick` advances `ChapterCombatLiveEnding` after the entire
Combat frame returns, so no timer/UI callback can retire its own frame owner.
The render hook calls `RenderUi()`. While Combat owns the borrowed session,
the ordinary `Ui::DrawDialog` path does not also advance/render that same UI.
The application releases this update provider before releasing the borrowed
gameplay session. The unused optional Ending binding has been removed to keep
exactly one production Ending tick path.

Failure cleanup clears `ChapterHost::game_script_bytes`, the actual source
byte cache. The separate `PALIV_GAME_OVER` request is deferred for the SDL
application to consume with `TakeGameOverRequest()` after Update returns.
The actual state-7 presentation/transition consumer is still required; taking
this request alone is not a completed game-over or Scene transition.

This source is awaiting normal application assembly and runtime verification.
It is not evidence that ordinary maze encounter/Scene return is already wired.

`sdl_game/ChapterCombatRenderHooksOwner` now delegates frame work to the actual
staged battle, SystemManager, console queue, timer owner, UI session and effect
geometry queue. Platform bindings precede entry; roster-dependent input, End and
quick-end bindings are acquired after staging and released after frame dispatch.
The original optional debug-text branch rejects when enabled until its drawing
consumer is supplied; it is not silently treated as rendered.

The native update chain distinguishes System timed events from GameObject
effects. `UpdateTimedEffects` therefore updates `ChapterCombatTimedEvents`, not
the effect playback group. The GameObject phase synchronizes attachments, sets
the real Combat camera and advances playback once. World/input advances the
actual Combat world's UV dictionaries using shared `GameWorldRenderer` and
`RwDictSchema` algorithms before dispatching pending camera-ray input. Rendering
reads the applied appearances for the BSP, environment layers and sky.
