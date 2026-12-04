# Poetry runtime

`giShowPoetry` (314) uses `ScriptPoetryWait` (original 0x5e8800) and the
shared visibility wait (0x5e8040). `PoetryResumeDialog` implements the
original 0x4b34f0/0x4b3720/0x4b3770 state, including 28 controls, the
0.61799997 threshold, seven-character pauses, and fade-out. Original PC
observation and limits are documented in `native/ui/poetry_window_runtime_native.md`:
live83 observed PoetryWindow1, natural completion and Pal4B; it did not
verify every alpha sample. There is no confirm-to-skip behavior in this path.

`ChapterPoetryUi` borrows a shared `ChapterUiSession` and `ChapterUiFrameManager`,
loads `layouts/PoetryWindow<signed id>.xml`, `imagesets/zi_0.imageset`, and
`fonts/system.font` through the CPK provider. The font registers the `system`
name explicitly referenced by the original PoetryWindow1 layout. It schedules
`PoetryResume` on the actual frame
manager timer. `PoetryServices` must retire before the UI and frame manager.
The application inserts it in the actual script service chain, advances the
frame manager timer and calls `PoetryServices::Advance` once in the original UI
update order, then completes any returned token on the owning script stack
outside `Tick`. `ChapterPoetryApplication` binds the actual GameServices
callback, handles that work in Scene, and restores it on close. Its `Observe`
reports the real invocation and completion token without driving either.
`Ui::DrawDialog` invokes the bound Scene overlay update after its existing
combat-owned timer update and renders the shared CEGUI desktop, including poetry.
System and Combat advance the shared frame timer in their own updates; the
poetry application only advances it in Scene while the page is visible, unless
the UI's existing combat binding owns that advancement. Cancel the service when retiring the game/session. The caller
must suppress world input while the poetry page is visible; it must not fake a
close or completion based on story values. Non-waiting calls still require UI
updates. No page is considered rendered until the real CEGUI draw has occurred.

Build and run `pal4_poetry_services_contract` for the isolated timing/visibility
contract. Its presentation is a test fixture; it does not prove CPK loading,
GPU output, platform timing or first-chapter completion. Actual CPK rendering,
frame ordering and original comparison remain application integration checks.

For the original-resource GPU fixture, include
`ports/tools/librw_host_probe/poetry_original_gpu_contract.cmake` in the host
probe after enabling `PAL4_HOST_COMBAT_UI`, then build
`pal4_poetry_original_gpu_contract` and run it with the original gamedata
directory and an output directory as arguments. It reads back initial, first
glyph, pause, fade and closed RGBA frames, checks the shared timer before the
poetry update, and retires a pending reset. This fixture explicitly invokes
the service; it is not evidence of a natural chapter route or pixel equality
with the original executable.
