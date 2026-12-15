# SDL Combat Pointer Dispatch

`SdlCombatPointerCommandDispatchHook` is the desktop SDL implementation of
`ICombatPointerCommandDispatchHook`. The Linux SDL loop observes each event
without consuming it and queues the latest `SDL_MOUSEMOTION` for its own
window. Existing keyboard/controller and CEGUI routing stays in place.

The 800x600 logical scene uses the same centered integer 4:3 viewport as
`FramePresenter`. Coordinates in the letterbox are dropped. When the Combat
frame owner has activated `CombatCamera`, its `PrepareCamera` callback can call
`DispatchPending(camera, 800, 600)`. The hook turns the normalized point into a
near-to-far ray from `CombatCameraProvider::RenderPose` and synchronously calls
the registered `CombatStartInputCallbackProvider` callback. The latest motion
event is coalesced; mouse buttons and controller axes are not mapped to hover.

The Vulkan RmlUi player instead sends its full-window normalized pointer to the
shared combat camera. That projection preserves the original 4:3 vertical
view window at 16:9 and wider and expands the horizontal view window. The same
fit is used for the rendered scene and its picking ray; fixed-canvas SDL keeps
its centered 4:3 mapping. This does not reposition battle HUD controls.

Target confirmation gives normal UI controls first refusal. In the 3D area,
the pointer first tries the closest collision triangle of a valid target. For
Vulkan desktop, a miss may fall back to the projected bounds of a skinned
target: the native clump collision uses undeformed triangles, which can miss a
visible animated target. Desktop does not use the extra padding reserved for
Android touch. Neither fallback applies outside active target selection.

The current Linux entry point creates this hook and observes SDL events, but
does not construct a production `CombatStartInputCallbackProvider` because the
ChapterHost Combat Ready composition remains absent. Until that composition
installs the provider and calls `DispatchPending` from an active Combat frame,
the event queue does not reach the shared hover algorithm.

`ChapterCombatInput` owns the actual stage-resolved target, hover, and SDL
hook for a live Start owner. Its installer saves the existing callback through
the System slot and restores it on close, including a nonzero Scene callback.
The application must retain this owner, forward SDL events to `ObserveEvent`,
and call `DispatchPending` while its CombatCamera is active. The HOST fixture
uses this same production owner; a standalone hook in the Linux loop does not
by itself bind the production input.

Switch input is intentionally not mapped to pointer hover. Its current loop
reads `Npad` A/B/X, d-pad and sticks for confirmation, back/skip, menu movement,
world movement and optional camera control. The source has no `hidTouchRead`,
`SDL_FINGER*` handling, or other verified original pointer/ray source. Reusing
those controller inputs for hover would collide with their existing gameplay
meaning. The desktop SDL mouse path is available for a host with a mouse; Switch
Combat hover remains unavailable until its own supported pointer input owner is
identified.

The old Linux projection and letterbox test was retired with that player.
