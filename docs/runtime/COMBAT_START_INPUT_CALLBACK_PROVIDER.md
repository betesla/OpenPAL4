# Portable Combat Start Input Callback Provider

`CombatStartInputCallbackProvider` implements the `ICombatStartInputCallback`
consumed by `CombatStartReadyOwner`. It composes two distinct layers:

- `CombatTargetHoverInputOwner` delegates the shared Combat render callback
  install and hover dispatch to the actual `CombatTargetInputOwner`.
- `ICombatPointerCommandDispatchHook` is the platform boundary that registers
  and removes the callback for pointer/ray updates.

The event contains normalized screen coordinates and a world-space ray. The
platform must derive both from the currently selected CombatCamera and dispatch
synchronously on the Combat owner thread while that camera is active, or queue
the event until that owner can make the camera active. The hover owner rejects
dispatch outside its active CombatCamera scope. The hook's `Uninstall()` must
stop future delivery and wait for in-flight callback dispatches to finish before
returning.

Install is transactional: it installs the shared `CombatTargetInputOwner`
callback first, then registers the platform hook. If registration fails, it
removes any partially published hook and closes the target owner. Close removes
the platform callback before restoring the shared render callback. Destruction
closes the binding and terminates if either callback cannot be retired; callers
must retire this provider before the borrowed target, router, camera, stage, and
platform callback-slot owners. `Available()` reports whether those owners still
exist and remains true after installation, matching `CombatStartReadyOwner`'s
second binding validation immediately before `combat_prepare`; `Installed()`
reports the separate registration state.

## Evidence And Host Gap

The original `CombatSystemStartRender::Install` (`0x5756D0`) saves
`CombatSystem+428` and installs the shared RenderSystem callback (`0x574DF0`).
The native path `NativeCombatMouseInput::DispatchMouse(12, config+12)` forwards
the real mouse event through `RenderSystemFunctionDispatcher` and the live
`GameRenderState+84` callback to `NativeCombatMouseTargets::Update`.
`CombatTargetInputOwner` reuses that shared callback/dispatcher/selection path
and resolves hits through the real portable Combat actor registry and renderer.

Linux now has `SdlCombatPointerCommandDispatchHook`: `sdl_game/main.cpp`
observes SDL mouse motion without consuming it, and the hook queues a logical
canvas point for `DispatchPending` during an active CombatCamera frame. The
production Ready/Frame composition still does not construct
`CombatStartInputCallbackProvider` or call `DispatchPending`, so current Linux
gameplay does not deliver these events to `CombatTargetInputOwner` and Ready
must still fail closed when no callback provider is supplied. `ChapterHost`'s
`SetChapterInteractionInput` remains scene confirmation/text/status input;
Android's `nativeCeguiPointer` remains routed to CEGUI. Switch has no verified
touch/pointer ray source and its existing Npad mapping remains assigned to
confirmation, back/skip, menu/world movement, and optional camera control.
The existing target owner covers hover; this provider does not add command
candidate enumeration or selection confirmation.

Relevant current paths are `game/ports/windows_rw/renderware/combat_mouse_input_native.cpp`
(`NativeCombatMouseInput::DispatchMouse` and callback thunk),
`game/core/combat/combat_system_start_render.cpp` (shared callback installation),
`game/core/combat/combat_target_input_owner.cpp`
(`CombatTargetInputOwner::DispatchHover`),
`game/app/sdl/combat_pointer_dispatch.h` and
`game/app/sdl/main.cpp` (desktop mouse event observation),
`game/core/session/game_session.cpp` (`SetChapterInteractionInput`), and
`game/ports/android/app/src/main/cpp/android_runtime.cpp`
(`Java_org_pal4_port_MainActivity_nativeCeguiPointer`). The missing production
owner is the platform's Combat pointer/ray command dispatcher and its callback
registration, not the shared target-selection algorithm.

This is an integration-ready owner contract, not evidence that Android, SDL,
Switch, or ChapterHost currently delivers Combat pointer events.
