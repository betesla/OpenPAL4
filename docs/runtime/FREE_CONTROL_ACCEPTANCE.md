# Free-control paired acceptance protocol

The original read-only investigation was on 2026-11-04 with Android 0.2.32.
Android 0.2.34 now has device-tested held-image redraw, 17ms stepping and live
Session diagnostics; see `../ports/android/安卓帧调试与对照_20261105.md` for evidence.
The original PC frame gate and cross-platform directional input equivalence
remain unverified. The retained PC fixture PID 10732 is a historical identity
and must be revalidated before use. Its Q01 baseline after dialogue 25 and
tutorial close is position (-579, 56, -421), yaw 174. Never treat that settled
checkpoint as proof of matched frame timing or movement.

## Existing controls and limits

Correction: the existing Android build does not use `DebugPlayback`; the
following commands describe the shared Switch implementation, not Android
0.2.32. Android support was subsequently added in development builds and must
be validated against the actual installed version.
The shared `include/pal4/portable/debug_playback.h` accepts `PAUSE 1`,
`KEY UP DOWN`, `KEY UP UP`, `RELEASE_ALL`, `STEP N`, and `DEBUG_STATUS`.
`STEP` uses `1.f/60` by default or an explicit supported `STEP_MS` value,
independently of wall time. Android executes one complete credit per draw;
explicit milliseconds use the original `0x409280` float conversion constant
and float storage; 17 ms remains `0x3C8B4396`, while 18 ms is `0x3C9374BD`.
This does not emulate the original scheduler's wall-clock admission or cap.
The shared planner allows batches of at most eight. Wait for `pending_frames == 0` and
verify the `completed_frames` delta; do not repeat a timed-out request without
checking the same receipt. Debug commands accept an `@request-id` for bounded
idempotency. Verify the actual Android transport and D-pad mapping in the live
build before asserting that `KEY UP` is the same input as PC UP; modern analog
movement is a separate path in `src/free_control.cpp`.

For a debuggable development build containing the broadcast receiver, send a
command without restarting the Activity, for example:

```powershell
adb -s emulator-5558 shell am broadcast -a org.pal4.port.DEBUG -p org.pal4.port --es debug_playback DEBUG_STATUS
```

The receiver exists only while the Activity runs and only for a debuggable
build. As a fallback, deliver an Activity command with single-top explicitly
set; Activity intents can change the viewport temporarily:

```powershell
adb -s emulator-5558 shell am start -n org.pal4.port/.MainActivity -f 0x20000000 --es debug_playback DEBUG_STATUS
```

Quote commands containing spaces as one argument to `--es debug_playback`.
Supported commands are `DEBUG_STATUS`, `RELEASE_ALL`, `CANCEL_STEP`, `PAUSE 0`,
`PAUSE 1`, `STEP N`, `STEP_MS N`, `ADVANCE N`, and directional `KEY` DOWN/UP.
Read `debug_receipt`, `debug_playback`, `debug_frame`, `debug_rejected`, and
`debug_live` through the diagnostic snapshot protocol. `debug_live` is sampled
from the GL-thread Session before each command is applied, not from the cached
periodic status report. Frame counters include existing diagnostic counters and
do not by themselves prove all subsystems are frozen; compare the live player,
script, control and callback-queue fields as well. Published capture validity
must be checked separately. This interface and its screenshots still require
device-specific verification; it is not a claim of original input equivalence.

The established PC comparison gate is a separate opt-in original injector and
an outer-frame hook, documented in `game/ports/windows_rw/application/`
`comparison_frame_gate_native.md`. Its `0x8518` message queries with lParam 0
or grants 1..10000 outer frames; `0x8519` requests checkpoint arming. It holds
only at complete outer-frame end while servicing messages. The scripted input
device consumes posted key messages. It requires startup environment
`PAL4_COMPARE_FRAME_GATE=1`, `PAL4_COMPARE_SCRIPTED_INPUT`, and a fixed
comparison clock. Checkpoint bootstrap additionally requires
`PAL4_COMPARE_FRAME_GATE_CHECKPOINT=1` and actual ready Scene/control/arena,
portrait and timer queue. The gate singleton is initialized from environment;
the existing launcher explicitly disallows `ContinueExisting` with this mode.
There is no established supported live-enable command.

The live fixture's recorded runtime SHA256 begins `2BFB8D1411E9F076`; its
settings specify observation hooks, and its launch manifest identifies it as
an original-observation fixture. The documented comparison DLL build begins
`C904646E653F9CD7`; differing builds and missing opt-in are evidence against
assuming that this process implements the gate, not a runtime inspection of
its loaded modules. Do not send 0x8518/0x8519 to it as if supported. A fresh
instrumented original or a separately implemented and tested live-attach
adapter is required. The latter must hook the actual outer update, fixed clock,
scripted keyboard polling, window message dispatch and ready-state checks;
installing only an observer or only setting environment variables is not a
frame gate. Original adapter source is documented at
`I:/PAL4/projects/pal4_inject/src/runtime/comparison_frame_gate_hooks.cpp`;
the local `tools/reconstruction/original_first_ready_frame_gate.patch` contains only
the first-ready extension, not the complete adapter.

The original gate clock is integer milliseconds (documented 17..100); normal
Android gameplay uses wall-clock delta, and its new diagnostic step can select
17..50ms. Equal frame counts do not mean equal elapsed simulation time.
Android's 17ms queue is device-tested, but matching the PC's verified clock and
float conversion remains required before numerical equivalence is claimed. Also
verify that each PC outer credit and Android step invokes comparable gameplay
update counts and input polling, since outer frames can contain nested work.

## Minimal acceptance once both gates exist

1. Record process/build identities, 800x600 viewport, original secondary
   monitor placement, exact position/yaw bits, camera, control mode, scene,
   UI/modal state and timer state. Establish both sides held at complete frame
   boundaries, with no held input or queued credits. A checkpoint hold does
   not itself prove the gameplay baseline matches.
2. Establish D-pad UP to PC VK_UP mapping through actual input handlers and
   distinguish modern analog from legacy movement. Log input transitions and
   gameplay elapsed bits for the first update on both sides.
3. While held, send one UP down to each, grant exactly one comparable frame,
   wait for receipts, release UP on both, then grant one release frame. Capture
   exact positions, yaw, camera and movement/animation state after each frame.
   Stop on the first mismatch; do not use teleport, state writes, compensation,
   or different input counts to manufacture equality.
4. Only after the one-frame comparison passes, repeat in small bounded UP
   batches, comparing each held boundary and retaining screenshots plus an RGB
   difference image at corresponding completed frames. Report the exact
   dimensions, alignment and error metrics; a visual difference is evidence,
   not automatically a gameplay failure. Preserve all source captures.
5. Determine the real route from scene/event evidence and observed movement;
   no cave heading or key sequence has been established by this investigation.
   Stop at each interaction or scene transition and compare its actual trigger
   and state before proceeding. Existing `CHAPTER_SCRIPT_PROGRESS.md` records
   an earlier Q01 `func1006` request for `giArenaLoad(M01, 1)` rejected by a
   nonempty-monster gate; it is historical and not proof of the current build.

The existing `tools/reconstruction/pal4_pair_frame_gate.py` is a two-Windows-process
driver. Its `SteppedPair` requires both original and native receipts and cannot
be pointed directly at Android. A cross-platform driver must preserve request
journaling, verify the same receipt on timeout, compare the actual step and
input evidence, and never replay a partially sent command. No exact executable
paired movement command is currently supported for this live PC/Android pair.
