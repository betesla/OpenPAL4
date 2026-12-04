# Scene-labeled ordinary input for the M01 route

`pal4_chapter_mainline_probe` keeps the existing normal NewGame, bow-route and
post-walk input prefix. Its optional `--scene-waypoints FILE` continues with
bounded turn/forward input selected by the *currently loaded* scene name. The
file is diagnostic input only; it does not select scenes, set player state,
write story variables, invoke script functions or replace the Combat host.

The labeled file format is one scene header followed by one or more X/Z
coordinate hints. A route section can appear once per scene, with at most64
points. Scene labels are uppercase identifiers such as `Q01` and `M01`:

```text
scene Q01
0 100
scene M01
100 100
```

The section's points are consumed only after the scene is loaded and player
control is enabled, the main script is idle, and dialogue/tutorial overlays are
closed. A section first matches the actual `ArenaDescription.scene`; if there
is no such section, it matches the loaded world name. Thus `M01` selects the
normal M01 maze even though that world's scene identifier is `1`. The driver
sends the same ordinary direction axes used by the player controller;
the original collision, floor, event and CSB owners decide what happens. It
stops if the loaded scene has no route, a script or host error occurs, a route
finishes, or a bound is reached. Limits are two route sections,64 waypoints
per section,6000 active input frames per section,12000 active input frames
total,6000 waiting frames per section,24000 total continuation frames and
10000 prefix-plan frames. A valid but unused section does not itself cause a
scene transition.

## Normal-route boundary

The retired Linux SDL player used the same prefix and scene waypoints. The following records the 2026-11-12 test. See the [Vulkan route tests](../../game/tests/routes/vk_story_route.md) for the current workflow.

The application records `route-inputs.jsonl` with observed scene, player
position, heading, emitted axes and the stop boundary. It uses a fixed 0.017 s
step while the route is active, hands off to normal Combat UI at state 3, and
continues running. The input is diagnostic: reaching a handoff does not prove
a battle outcome or a return to the maze. The application owns its normal
event, UI, scene and Combat lifecycles; the route never writes player state or
invokes scripts. The retained ordinary SDL run described here on 2026-11-12 used original
slot 0 and reached the M01/1 Combat handoff, then entered the real Action and
Target owners. It confirms route execution through the first player Attack
dispatch, but not battle completion or a return to M01 Scene. Both the route
trace and `status.json` report `application_state_id`, the
actual `combat_request_assigned` flag, and `combat_lifecycle_phase` when its
runtime is bound; unavailable values are `null`. The lifecycle phase is not
the Combat System phase or a battle result. `script_state` identifies the
script VM state; `game_state` remains its legacy alias.

Add `--test-combat-inputs` to opt into the bounded SDL diagnostic player.
It keeps the 0.017 s step after route handoff, observes the actual choice,
player control, target and Ending owners, and queues SDL Return key events.
It never dispatches an attack directly or modifies HP, random state or outcome.
`combat-inputs.jsonl` records observations, injected events, and the result
key handler response; `combat-stage-N.bmp` captures state transitions. Success
requires a result-step 1 victory presentation with System result 1, its Return
handled by the UI, and M01 Scene state after the assigned request is cleared.
An early exit, runtime failure or 60,000-frame limit is incomplete/failure.
Screenshots are observations only; any comparison must include its separate
absolute RGB difference image. The retained run reached a valid Target,
confirmed it, returned to Action, and dispatched the real Attack callback; its
Combat result and Scene return remain unverified.

The earlier `ordinary-sdl-stunt-hint-route-20261112/` trace ended with
`target_active=false` and did not verify Attack. Treat that as a historical
boundary. The later `ordinary-sdl-identity-end-route-20261112/` trace records
Target active and valid at frame 7520, Target confirmation at frame 7534,
Action restored at frame 7535, and actual `BtnAttack` hit/dispatch for actor 3
after frame 7799. `status.json` still reports application state 3, an assigned
request and active Combat; no `result_step` was observed. Shutdown terminated
with `Combat must Leave and release all world owners before shutdown`, so this
run proves neither a result nor a return to M01.

The diagnostic driver's phase-2 confirmation-key loss has an independent
regression fix and that focused regression passes. The ordinary SDL route has
not yet been rerun with that fix; do not treat the fix or the earlier Attack
dispatch as a completed battle acceptance.

## Beyond the first encounter

The retained ordinary SDL route described above stopped after dispatching Attack in the first
random encounter; it has not observed that battle's result or return to M01.
The two later scripted battles and the exit from Qingluan are also unverified.
Result 1 plus Ending confirmation remains the acceptance rule for that random
victory, not a general battle rule.

The original script source
`I:/Games/original/gamepatch/gamedata/EditData/script/M01.cs` shows that after
the Lingsha event sets story 10600, the `func2003` crossing starts dialogue
40061-40064 and Q01 memory 40065-40094; `func2004` follows on return to M01.
After dialogue 40095-40160 it requests 2579/2580/2580 using
`giConfigCombatParam(true, 4, 2579, 2)`. Its second request follows the magic
lesson and requires `giCheckMagicMastered()`; it requests 2602/2580/2580 with
`giConfigCombatParam(false, 7, 2602, 2)`. The original script continues
directly after each `giStartCombat`, without an explicit result branch.

The original-backed `CombatExtendedActorCallbacks::HandleActorCombatEvent`
dispatches the configured result when the configured Monster ID and turn
count match. Retained paired runs observed result 2 and an actual Scene return
for the respective fourth and seventh turns; the first used 14 actual defense
keys, the second used magic, defense and items. These historical runs used
controlled CRT random state and bounded comparison; they are not evidence that
the current SDL application or natural-RNG policy completes either battle.
The detailed receipts and limits are in
`game/ports/windows_rw/renderware/m01_mainline_comparison_native.md`.

Do not conflate result 2 with defeat result 0. The original-backed
`CombatBattleEndDispatcher::Handle` presents rewards for result 1, schedules
the defeat banner for active result 0, and takes the close path for result 2.
`CombatSceneUpdate::CompleteFrame` sends alternate-mode result 0 to state 7;
otherwise it returns to state 1, with a boolean result in the transition XML.
The Scene owner retains the original numeric result: `WorldState` treats 2
as a distinct return path. Therefore a later acceptance player must identify
each encounter from its actual request/configuration, preserve the observed
numeric result, and verify its real close and Scene return. It must not require
the victory Ending page for configured result 2, nor declare a result 0 return
to be a scripted result 2. `CombatSystem` result starts at 1, so sampling that
field before the actual end sequence alone is not proof of victory.

`TestCombatInputs` also has opt-in `m01_first_scripted` and
`m01_second_scripted` policies. They require a matching applied request
configuration while assigned, an observed real EndSequence result 2, and
the subsequent M01 Scene return with the request cleared. Their optional
evidence argument is a contract for a live observer, not a source of game
commands. The SDL application selects them with `--test-combat-inputs
--test-combat-policy m01-first` or `m01-second`; the default policy is
`random`. It reads the applied configuration from the live System owner and
observes the actual EndSequence result synchronously before the factory
completes the Scene transition. The observation is written to the receipt.
The existing automatic input chooses Attack and is not the historical defense
and item policy, so these acceptance policies alone do not establish that the
turn-limited battles can be played to their configured result. An unrelated
encounter returning to M01 remains incomplete for a selected scripted policy.

When the real tutorial modal is visible, the SDL input layer gives its
confirmation priority over Combat input. Keyboard or controller confirmation
clicks the original CEGUI `BtnOk` at its layout-derived center; mouse input
uses the same 4:3 canvas mapping and remains within the modal. The diagnostic
player records the tutorial generation and ID and waits for it to close before
requesting an Action. On 2026-11-12 the current HOST original-layout contract
passed with `PAL4_TUTORIAL_ONLY=1`: it exercised the original CPK tutorial
rendering and scrolling, confirmed through the actual `BtnOk` center, and
verified one-shot retirement of its waiting token. The SDL dummy input test
also passed. The HOST log is
`H:/PAL4/artifacts/combat-mainline-20261111/tutorial-modal-ui-root-20261112.log`;
raw screenshots and layout data are in the sibling `tutorial-modal-ui-20261112`
directory. An earlier isolated run against older pilot libraries exited before
the tutorial capture; that historical failure is not the current HOST result.
The complete ordinary route through battle remains under test.

Combat Action keyboard selection now constructs the shared 4AF160 mouse
event and directly calls the real Oiram button's Down/Up handlers. The SDL
adapter supplies the center of the current CEGUI screen rectangle; the native
Win32 helper retains its own original raw-layout center calculation. This is
an explicit platform coordinate boundary, not a claim of identical event
geometry under every alignment or overlay. Set `PAL4_TRACE_COMBAT_CLICK=1` to
record the former calculated point, both rectangles, the actual target hit,
direct event results and the Attack callback. The retained ordinary route
confirmed a real Target and dispatched Attack; its result and Scene return
remain unverified as described above.

The historical `pal4_m01_teaching.py` event driver uses actual EVF geometry but
prepositions near event boundaries; it is not a continuous ordinary-input
route. After the second battle the script reaches story 11100 and `func1001`
loads M01/2; later tomb dialogue and story 11400 are not an exit acceptance.

First-chapter departure acceptance requires the actual original Q01 departure
sequence: observe the poetry, `Pal4B.bik` movie operation, story 20200 and
the subsequent load of M02/1 (`Q01.cs` lines 1052-1065). Record actual media
completion or an explicitly identified skip; a skip does not prove playback.
Q01's separate `func1007` can also load M02/1, so observing that map alone is
not proof of the departure sequence. Continue from the real preceding story
and ordinary input without setting story, position or results in the driver.

Linux SDL now composes `ChapterSystemApplication` and the shared Magic page;
the original-save mastery and learning contracts are recorded in
`M01_MAGIC_LESSON_BOUNDARY.md`. Those contracts and source wiring do not prove
the complete script-driven lesson or either scripted battle in an ordinary
SDL run. The Switch entry point now composes the System application owner,
state, input and render path in source, without a new cross-build or device
test. Its Combat bootstrap and spatial audio integration remain incomplete;
no Switch lesson or departure is established by the Linux or historical Win32 evidence.

An unplayed `func2003` route candidate was derived on 2026-11-12 from the
original `M01\1\1.evf` CPK member. Its EVF record 3 is named `ev_M01_1_7`,
type1, and calls `func2003`. The exact source package
`scenedata.cpk` has SHA256
`1cec9484ab148144e8db398f07a400221e99d403aea1276aa9c5900ed8237136`; the
original floor member `M01\1\1_floor.dff` is 59,122 bytes with SHA256
`c0997fe46048578dc01b6a826c395c4b5272a18bf0cdc568e53c65b94bb1dafe`; its
exported member `original.evf` has SHA256
`d288f430ed327757a2b398628c9b7cd0d87bd0bcf501c7542db9c3e50564c5f4`.
The script source `I:/Games/original/gamepatch/gamedata/EditData/script/M01.cs`
has SHA256 `b67da7310c48d2c187f4fb6247cd920c587fe281f07fb5c3e35be4c6a9ad4ccd`;
`func2003` is at lines406-450 and guards the crossing with story10600.
The embedded 680-byte event DFF has SHA256
`b7aff63d0e450712ea383d576df58ed888d571162372bb482802e3ca3238df79`; its
normalized collision view has SHA256
`0e6a254b925edcfc38fcf6a15841a67c98e21f3cf5ca6c0f9db6133000174211`.
The exported floor geometry has SHA256
`8a5cf0357fe080cdc439ffdf9f636476bda1b9c67cf5fa787456bf2bd1bebf2a`; the
event-triangle report has SHA256
`dc8af2a35dea1d5e6e2f2daa8a9f3455fd5395db046948f8543a5ecf7d9b8a49`. Both
reports and the exact original floor/EVF members are under
`H:/PAL4/artifacts/combat-mainline-20261111/m01-func2003-event-floor-20261112/`.
The HOST exporter was built from the existing diagnostic sources with:

```sh
wsl -- bash -lc 'cmake --build /home/dministrator/pal4-builds/pal4-host-egl-20261112 --target pal4_ca11_camera_object_host_contract pal4_navigation_geometry_probe -j 6 > /mnt/h/PAL4/artifacts/combat-mainline-20261111/camera-geometry-seeded-build-20261112.log 2>&1'
/home/dministrator/pal4-builds/pal4-host-egl-20261112/pal4_navigation_geometry_probe /mnt/i/Games/original/gamedata M01 1 /mnt/h/PAL4/artifacts/combat-mainline-20261111/m01-func2003-event-floor-20261112 --event ev_M01_1_7
```

The source report lists only original `scenedata.cpk` reads; no runtime
collision cache was used.

The exported event is a double-sided world-space quadrilateral. Its projected
surface overlaps EVF collision triangles2/3 and the shared edge of original
floor triangles1190/1193 at X/Z `(441.7095,-824.1151)`; the interpolated floor
Y is `-59.7708` and the event-surface Y is about `4.64`. The 64.4-unit vertical
separation means actual player collision overlap still requires a real route
run; the projection alone is not proof of an EVF crossing.
Offline A* over the original 1,339-floor-triangle graph emitted 49 ordinary
input waypoints, 2,954.8 X/Z length, ending at that projected overlap candidate.
The raw X/Z input and evidence are
`H:/PAL4/artifacts/combat-mainline-20261111/m01-func2003-event-floor-20261112/func2003-after-battle-candidate.txt`
and `.json`; their SHA256 values are respectively
`4b53d7883816a791071698a996346a8bb33452de0df43d9fc3c4e95560506a32` and
`8a0dfd4a7bda7e7596e36ee1af5be4645ca0e5f3ae0359f8ddb29584cf6e5e98`.
The start pose `(-121.099,1293.47)`, yaw98.8877, comes from the final live
Combat handoff row in
`H:/PAL4/artifacts/combat-mainline-20261111/ordinary-sdl-camera-affine-route-20261112/route-inputs.jsonl`
(SHA256 `00b1d173ef4aa0efd4f9d61505915b3cdc2b8eeafa3d717a88997c49b366394f`);
it is an entry-pose proxy, not an observed post-battle return pose. The
candidate has not been played
through ordinary input and does not verify EVF activation. Only after that
real crossing may original `func2003` apply its own position change to
`(153,-126,-893)` and load Q01.

The original save slot 0 was also run through this route on 2026-11-11.
The load-menu and save-state contracts passed, and ordinary input proceeded
from Q01 into M01. After 7,196 host steps and 2,279 waypoint frames, the
probe stopped at M01 waypoint 45 with the same unbound Combat runtime owner
boundary. Application state remained 1 and no Combat request or XML was
assigned. The exact command, original-save and input hashes, per-frame input,
and boundary are recorded in
`H:/PAL4/artifacts/switch-librw-test-20261110/save-route-ordinary-20261111/`.
This offscreen llvmpipe run does not establish battle playability or Switch
performance.

The `normal-route-m01-20261111-recovered` offscreen run starts at NewGame and
uses the recorded bow prefix, the existing Q01 cave waypoints and the existing
M01 floor A* waypoints. It reached Q01's actual cave event, committed M01/1,
finished the M01 opening at story10600, and pushed the original
`M01::func2002()`. The M01 route began only after the scene and its controls
were ready; its observed spawn `(-405,40,2159)` matched the first waypoint.
The run recorded 4,203 active route frames over 15,011 host steps.

The first real Combat handoff stops at `registered Combat state has no bound
runtime owner` (last service75). The registered state remains1; the script is
still in `func2002` at instruction1962, bytecode offset11756, opcode13. Runtime
readiness rejects this transition before it assigns the request, so there is no
state-owned Combat XML to save. This is evidence for the normal request/readiness
boundary, not successful Combat Entry or a playable battle. The exact reports,
input hashes, command, media counters and logs are in
`H:/PAL4/artifacts/switch-librw-test-20261110/normal-route-m01-20261111-recovered/`.

Both opening movies were skipped through the active SDL `Media::SkipMovie`
consumer as diagnostic debug input; two music operations started with dummy
audio output. This does not verify physical sound or movie playback. The run
used SDL offscreen at800x600 with the llvmpipe renderer and no original-process
input.

The companion `run_normal_route.py` takes the existing raw Q01 and M01
waypoint lists and generates this labeled input inside its fresh evidence
directory, preserving hashes for both source files and the combined result.
It requests the real SDL Media consumer and
sets `SDL_VIDEODRIVER=offscreen` and `SDL_AUDIODRIVER=dummy`; the probe fixes
its render target to800x600. The build must enable the shared
`PAL4_REAL_MEDIA_COMPOSITION` sources with the configured SDL_mixer/MPG123
transport. Media is constructed after `BeginNewGame` and destroyed before
`StopGame`. With this option the probe polls the actual consumer and does not
complete media commands by itself. The runner's `--skip-movies` option calls
`Media::SkipMovie` on the active consumer as a bounded diagnostic debug input;
it does not claim movie playback acceptance. Reports include transport
binding, music-start and movie completion/skip counters; dummy output does not
establish physical audibility. The runner creates
a fresh evidence directory with the probe's reports, `probe.log`, separate
stdout/stderr files, exit code/signal, input and executable SHA-256 values, and
the observed `boundary.json` or its parse error. Exit code0 means
only that the diagnostic saved its result. The wrapper marks the Combat state
reached only when the application state is actually 3 and the normal Chapter
Combat runtime has assigned its request. An error earlier in M01 loading is
the observed readiness boundary, not a battle request or acceptance.

This mode is an input and boundary recorder, not a playable Combat host. It
does not override `ChapterHost::combat_host` or bind synthetic Combat services.
It records whether the normal Combat request was assigned and which registered
application state was current, and writes `combat-request.xml` from the actual
assigned state-owned document when one exists. Battle Entry, player commands,
outcomes and return to the maze
remain separate acceptance requirements.
