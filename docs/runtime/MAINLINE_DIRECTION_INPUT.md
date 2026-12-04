# Ordinary direction input through the librw mainline

The optional `--existing-ui --walk` diagnostic first executes the original CSB
new-game flow and retains64 unlocked idle frames in Q01. It then requests
forward input through ChapterHost input_x/input_y for120 frames, followed by
60 frames with released input. The same existing DirectionInput/controller/
movement/event owners consume those values. The driver never sets a player
position, angle, story variable, collision result or event-completion flag.
The logical step stays0.017 seconds and loaded scene frames are actually drawn.

Existing UI owners supply their real HUD/status/damage bindings without UI
implementation changes. Dialogue remains single-page logical presentation.
If walking produces a dialogue the driver stops before automatically confirming
it. The180-frame endpoint label is scene-independent; walk_start_scene and
scene distinguish the actual start and end scenes. Exit0 is a diagnostic result,
not acceptance of the full chapter or original movement fidelity.

## Results (2026-11-10)

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/mainline-walk-20261110`.

Two SDL/offscreen runs complete180 movement frames at overall step4646,
with4621 scene draws and50 earlier dialogue confirmations. All180 parsed
walk-frame records, final navigation/controller reports and dialogue input
logs match exactly. The driver now records the actual GL renderer string:
`llvmpipe (LLVM 20.1.2, 256 bits)`.

Forward input reaches the actual Q01 EVF and pushes original `func1001()` once.
That CSB function performs the ordinary Q01→N01 scene entry and its own position/
camera setup. The driver continues normal input across the transition; it does
not teleport the player into the house itself. The final script context is
finished without an error. The final position is approximately
(-214.201004,6.70114183,4.82375193), with exact float32 words
(3277206389,1087795137,1083857965). Controller activity is observed for118 frames
and position changes for95 frames. After the release edge is consumed, the
last59 frames retain identical position words and an inactive movement result.

The trace's input_y field is **post-update host state**, not the pre-update
request. Original controller/scene script processing clears that state at
movement frames60 and89. A first validation incorrectly required it to remain1
throughout the requested hold. That failed assertion is retained in
replay-failure.json with its corrected interpretation; no game logic or trace
was changed to remove the resets. Both full traces agree on those resets.

The first capture's old endpoint label mentioned Q01 even though its scene
field correctly reported N01. The final diagnostic uses the neutral
direction_input_180_frames label and separately records walk_start_scene=Q01.
The complete movement records are unchanged by that reporting correction.

The Android native helper builds and its changed source passes ARM64 syntax.
Android runtime validation remains pending because ADB lists no connected
device and the prior emulator process exited. No application package or
Switch executable was built. No original reference process input/writes occur.

## Scope

This validates actual ordinary-input movement, EVF dispatch, original scene CSB,
persistent scene-resource handoff and continued librw frame execution for this
short route. It does not establish original-PC same-input numeric/visual parity,
all movement/collision/animation behavior, original whole-frame acceptance,
Android/Switch hardware behavior, bow collection, cave/battle progression or
the first-chapter endpoint. Existing pixel comparison failures remain open;
the software renderer is not a replacement image baseline.

Explicit invocation, with a fresh output directory:

```text
GALLIUM_DRIVER=llvmpipe SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy pal4_chapter_mainline_probe GAMEDATA NEW_OUTPUT --existing-ui --walk
```

The optional [post-walk input plan](MAINLINE_POST_WALK_INPUT.md) extends this
checkpoint with bounded ordinary movement/confirmation and interaction traces.
Its separate results do not change the acceptance scope of this 180-frame run.
