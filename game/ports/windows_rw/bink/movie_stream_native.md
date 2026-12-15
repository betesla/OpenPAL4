# Shared movie transport for script and title presentation

2026-11-08: `NativeMovieStream` extracts the existing script player's packed
movie opening, BGRA decode/upload, frame-clock polling and final-frame latch.
It uses the existing original Bink DLL, Miles driver and CPK package source;
there is no replacement codec or UI dependency. Its public header also has no
AngelScript, Win32, RenderWare, CEGUI or RmlUi header dependency.

Packed VideoA and VideoB remain the first sources. If neither contains the
requested validated member, the same Bink decoder may open an unpacked original
from `gamedata/VideoA` or `gamedata/VideoB`. This supports installations with
extracted video assets; script completion and ordinary Escape handling are
unchanged. A private gameplay replay opened the original unpacked `1A.bik`,
entered movie state 12, and used Escape to continue into Q01/N01. Evidence is
under `G:/codex-builds/pal4/hidden25/runtime/compare-native-88084-1971370000.json`
and `compare-native-88084-1971370002.json`.

The stream borrows its frame sink and the live Miles driver. It owns the
decoder, extracted temporary source and pixel buffer. Open failure closes the
source; Close clears readiness and is repeatable. Tick reports completion on
the poll after the last uploaded frame, preserving the existing opportunity
to draw that frame. The consumer dispatches completion and closes the stream.

Ordinary Windows play can continue when Miles cannot open the audio device.
The transport then opens Bink with an empty audio track selection and keeps the
same frame clock, uploads and completion dispatch. Audio fixtures still require
a live Miles driver.

`NativeScriptMoviePlayer` now consumes this transport. It still owns route
selection/rollback, actual script suspension, state12, game-audio mute/restore,
completion consumption and final-movie Logo return. No dummy script context is
needed for a future title consumer. Title music fade and page-return policy
must be implemented in that consumer, rather than borrowing script policy.

## Validation

- `pal4_angelscript_movie_native_tests`: new context-free transport case decodes
  all855 original1A.bik frames, observes completion only after final upload,
  repeated Close, missing-file failure and successful reopen. Existing original
  NewGame movie and routed/cancel/final completion checks remain active.
- `pal4_native_routed_movie_state_original`: existing actual DLL/GPU route and
  script/state-return cases pass. Their observing Scene/Loading endpoints do
  not claim full arena loading or title UI acceptance.
- `logs/movie-stream-ctest-20261108-a.log`:13/13, comprising the two movie tests,
  ten RmlUi tests and main-menu dispatcher boundary test.
- `movie-stream-game-20261108-a/acceptance.json`: same application executable,
  real NewGame, two ordinary movie Escape inputs, actual Loading and original
  dialogue continuation,708frames; hidden/muted, source settings and observed
  desktop preserved. This is script playback integration, not Movie menu proof.
- Application build: `logs/movie-stream-build-20261108-a.log`; movie test build:
  `logs/movie-stream-tests-build-20261108-a.log`. Evidence root:
  `H:/PAL4/objs/rmlui-migration`.
- `logs/movie-stream-headers-20261108-a.log`:33 standalone public headers,
  including the new transport, compile without UI/platform/render include paths.
  The NewGame framebuffer was inspected; it shows the original first dialogue.

Application SHA256:
`847ccea687113dd29a61f2c4a08b35f8ff1d73af8cf4a2ed8c554a5914ffad33`.
Assets remain `overlay-resource-data-v2`, manifest
`00a5f0c0e19dc368baa7ef7092234b3b340278a06ccbfeae64164eeb39d5234e`.

## Subsequent title integration

The Windows title consumer is now wired through NativeMoviePresentation and
ordinary views. It uses the verified public Bink Pause export and the original
window's post-advance completion policy; the script policy above remains the
default. Shared-stream tests cover both policies and real pause/resume. The
original1-second music stop/3-second P01-1 return and Logo video-before-UI order
remain in their existing service/algorithm layers. The title flow, current
receipts and remaining scope are in
[Movie presentation](../ui/movie_presentation_native.md). The earlier evidence
above describes the initial extraction, not the final application binary.
Full UI migration, other platforms and CEGUI retirement remain open.
