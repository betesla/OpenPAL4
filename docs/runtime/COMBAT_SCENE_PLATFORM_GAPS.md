# Combat Scene application bindings

`ChapterCombatScenePlatform` supplies `ICombatSceneServices` using the chapter
console/hint/request owners, original typed GameRenderState, System state,
settings, named camera provider and SDL CEGUI UI. It also supplies Entry
rollback. Its constructor requires the real UIFrameManager enable owner and
`ICombatSystemUiRuntime`: the latter drives the shared CombatSystemUi close
algorithm, including Combat windows and both hint variants. Neither required
application owner is currently available, so the provider must not be used to
claim Combat readiness until those bindings exist.

The remaining bindings need actual application owners and consumers:

- Entry saves GameRenderState offset 1412, writes 0, then saves offset 1364
  and writes 1. Leave restores both values. `GameConfigInitializer` initializes
  both to 0. Offset 1364 gates `DebugTextCollection::Add` and the text overlay
  draw in `GameRenderFrameCoordinator`; it is not a `GameDataEntries` index or
  `SceneUi::game_state`. Its portable debug-overlay consumer and the consumer
  of 1412 remain to be established.
- SDL `Ui::SuppressScenarioDialog` keeps the actual CEGUI dialogue page hidden
  across frames without completing a suspended script wait. Combat Entry and
  Leave/rollback must call it with true and false respectively.
- The mode-2 choice needs the original GameString 110, a real CommonDialog
  using mode 3 and a lifetime-safe callback into `StartAssignedRequest`.
  `ChapterCombatSceneUi` loads the original CPK layout and implements the
  shared `MessageBoxDialog` constructor, show and click paths. The SDL `Ui`
  exposes the prompt and navigation. Switch routes left/up to Yes, right/down
  to No, A to confirm and B to No; it suppresses scene interaction and the
  ordinary dialogue confirm for that input. The application must bind
  GameString 110 and close the prompt on Leave/rollback, invalidating its
  callback. Original CPK integration passed the Linux EGL tutorial UI test on
  2026-11-11, including Yes/No and callback cancellation; a complete battle
  still needs verification.
- `CombatCameraProvider::Activate` is a scoped render activation, not the
  selected camera. Entry selects MainCamera for quick combat and CombatCamera
  otherwise. Selection now reaches the actual frame/device consumer; normal
  ChapterHost Entry and waiting-frame composition remain unbound.
- Combat UI enable/close requires the real application owners, including input
  and drawing paths. The System owner supplies force-normal and waiting state;
  the dialog settings owner supplies the choice mode.

`CombatStateLifecycleBridge::Enter` must invoke the optional Entry rollback
facet on exception because a partially completed Entry cannot rely on Leave.
The platform restores each saved flag and invalidates the pending choice on
rollback; ordinary Leave performs the shared close algorithm first.
Once Entry has returned and an asynchronous choice starts Combat, a Start
failure faults the active lifecycle. The prompt is cancelled, saved flags stay
owned until ordinary Leave, and Render/Update must reject the faulted state.

These are integration gaps, not evidence that the original behavior is absent
or that the first battle is playable. The native reference is
`game/ports/windows_rw/renderware/combat_scene_entry_native.cpp`; its Windows UI and
camera owners cannot be substituted directly for portable platform owners.
