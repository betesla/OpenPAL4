# Controller Status Windows

The original `0x426D10` resolves `ClickGameWindow` for mode 1 and
`RepeatGameWindow` for modes 2 and 3. In SDL, `RmlChapterUi` binds the two
RmlUi pages through `StatusWindows`, backed by the original layouts and atlas.
It reads their actual visibility and pointer position and delegates timer,
progress, click, key and range operations to the shared original lifecycle
algorithms. Its input methods take original key and mouse codes.

The UI requires the real `0x4BFED0` scene state event consumer for modal
changes, supplied by `SceneUi::ShowScene`. Both original `0x49F5D0` and
`0x4A2090` pass it the inverse of the modal value. Its `Open` method is an endpoint for the
original `0x426B70` UI event consumer, not a replacement for status activation.
ChapterHost borrows the actual owner while pages live; constructor binding is
atomic and destruction revokes it. 426D10 reads this owner's actual visibility/range,
and mode1 lookup uses the actual PlayerRoster identity. Status activation and
completion now use the shared 426B70/426D10 algorithms with the scene's player,
monster, effects, sound and HUD owners. Missing owners fail explicitly.

The SDL event loop routes keyboard and pointer events directly. It passes
semantic confirm edges to `RmlChapterUi::StatusGamepad` **before** suppressing
field input, including the frame that closes a page. Do not also feed this
sample through `SetChapterInteractionInput` (the session-level input path).
Click consumes 36 Enter releases in 30 seconds. Only a new press on the
current page arms a release; re-opening, disconnect and focus loss disarm it.
Repeat consumes Enter on press, with the original inclusive 133..153 range.
The RW gamepad reducer uses the visible native owner and its opening generation
to deliver the same edges via `NativeStatusWindow::ConfirmGamepad`.
Android taps require a matching press/release;
cancellation does not synthesize a click. Simulation advances once after world
components when actual arena readiness permits it, following WorldState UpdateUI
ordering; rendering does not advance this timer.

The SDL `pal4-vulkan-touch-hud-contract` exercises the rendered status pages
with a process-local virtual controller on Windows. This is not a device run.

## Historical CEGUI verification

The original-resource Android EGL test passes construction/binding, duplicate
owner rejection, thirty-six confirmation releases, timeout, Repeat pointer range,
key handling, no confirmation leak and destructor revocation. Commands/hashes:
H:/PAL4/artifacts/android-mainline-wave16/cegui-results.json. This is a controlled
resource contract, not a naturally triggered gameplay status-mode acceptance.
The damage compositor requires an actual projection owner before changing HP.
Player +F4 is the mode-zero resource box maximum Y; the current portable source
uses the actor's bind box, so dynamic scale/refresh equivalence remains unverified.
The full controller frame and natural gameplay status-mode acceptance remain open.

Wave17 original-resource contract additionally passes compiled test-script
`giEnableSTS(2)` -> actual GameServices231 -> shared426B70 -> real Repeat page ->
Enter -> shared426D10 success, with original WA32 sound and monster pursuit
restoration. The arena is an explicitly empty controlled fixture; this does
not claim a natural CPK-script encounter. Original WA29..WA32 WAVs were copied
to the emulator with per-file readback SHA256, not replaced with dummy audio.
Wave17/cegui-results.json and status-sound-transfer.json record exact evidence.
Actual damage/font/queue validation is documented in DAMAGE_FEEDBACK.md.
