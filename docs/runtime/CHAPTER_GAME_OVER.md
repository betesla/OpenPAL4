# Chapter GameOver

`ChapterGameOverState` is a registered-state candidate for PALIV_GAME_OVER (7).
It delegates the original 20-byte image, five-second timer and opacity calculation
to `CombatTransitionOverlay`. Its supplied Logo callback must defer state 0's
transition until the current frame dispatch returns. Leave clears the shared
state and retires the supplied image owner. The state is not yet registered in
the SDL application.

`ChapterGameOverImage` opens the original UI CPK for `CombatOver.PNG`, decodes
the PNG and owns a backend effect renderer and full-screen quad. Its caller must
perform resource creation and retirement at the device's idle boundary and call
`PrepareFrame` before beginning the actual render frame. The focused
state contract is `game_over_state_tests.cpp`; it drives Entry directly
and is not a natural defeat test. The state and screen effect HOST contracts
passed on the shared build.

The `pal4_chapter_game_over_gpu_contract` HOST build and run passed using the
original `ui.cpk` image. At 0 and 2.5 seconds, respectively, the captured
800x600 images had 464302 and 463849 non-background pixels; 464302 pixels
changed, with RGB energy decreasing from 223074500 to 111188112. The test also
verified the five-second deferred Logo request, idle image release and reentry.
The log is `H:/PAL4/artifacts/combat-mainline-20261111/game-over-gpu-root-20261112.log`;
captures, pair and absolute RGB difference are in the adjacent
`game-over-gpu-20261112` directory. This direct-Entry contract does not establish
natural defeat or an actual GameOver-to-Logo/menu transition.

Original 41F8B0 jumps to 41EFD0, which resets the screen effect render parameters,
including alpha_start=255 and phase=1, without clearing script waiters. The
portable `ScreenEffectServices::ResetRenderParameters` preserves pending tokens
and applies those parameter values; the separate `Reset` clears waiters for
session teardown. Original Logo Entry 58F930 saves settings, initializes UI, music and ZJM
and creates its Dialog effect. A real state 0 owner and the Chapter-to-menu
resource lifecycle remain required before this transition can be connected.

## Application boundary

`ChapterCombatFactory::Tick` calls `CompleteCombatFrame` after the ending owner
has retired its borrowers. The alternate failure branch currently sets a private
`ChapterCombatUpdatePlatform` request without a consumer. Record that request
in the application and drain it after `CompleteCombatFrame` or Combat Update
returns, with the device idle. Register the actual state 7 owner before Combat;
the registry transition then calls the real Combat Leave before GameOver Entry.
The separate Logo request must also be drained after state 7 Update returns,
before a further GameOver Render can run. Handle both normal Update and the
post-render `CompleteCombatFrame` route without advancing the timer twice.

GameOver rendering needs its own main-loop path: select the image's parallel
camera while the device is idle, begin the frame, dispatch state 7 Render, then
end and present it. The Scene `DrawChapter` path prepares the old world camera
and scene UI and is not this path. Resource creation, image release and state
transitions must occur outside a live render frame and synchronous state callback.

Current Chapter shutdown is coupled to the registry: `StopGame` invokes the
Combat bootstrap first; factory retirement shuts down `ChapterApplicationStates`
and its entire registry. An active GameOver owner cannot pass registry shutdown,
and invoking shutdown inside a Logo Entry would reenter a transition. Furthermore,
`ChapterMainMenuUi`'s ZJM playback borrows the ChapterHost effect documents and
textures that `StopGame` destroys. Constructing that menu before `StopGame`
would therefore leave dangling borrowers. Split or re-home the state registry
and Chapter/Combat resource retirement so the old Chapter can retire without
destroying the registry in its transition. Preserve the original order
GameOver Leave (including idle image release) -> real Logo Entry, with settings
save and actual ZJM, UI camera, menu, effect and music owners. Only after those
owners exist can state 0 be published. The existing menu's NewGame and Load
callbacks can then consume input; their Chapter restart must not destroy the
menu's borrowed resources before menu retirement. This is a required integration
change, not evidence that the ordinary defeat-to-menu path currently works.
