# Switch first-chapter playable target

## Current scope (2026-11-11)

The normal Linux NewGame diagnostic now reaches M01/1 and the real Combat
readiness gate through ordinary inputs, existing UI owners and actual SDL Media.
`normal-route-m01-20261111-recovered/driver.json` records15011 host steps,
14985 draws and4203 active waypoint frames. M01's actual spawn matches
(-405,40,2159). At story10600/service75 the original M01 func2002 reaches
instruction1962/bytecode11756, then fails `registered Combat state has no bound
runtime owner`. Registered state stays1; no request is assigned, so no Combat
XML is claimed. This route has no starting-story or Combat-host override.
Two opening movies were explicitly skipped through the real consumer; two
music starts used dummy audio. This does not validate physical sound or movie
playback. Earlier first-load GL1282 was resolved by explicit external-renderer
state handoff; see [MEDIA_GRAPHICS_HANDOFF.md](MEDIA_GRAPHICS_HANDOFF.md).

The earlier controlled request receipt remains separate evidence:
A controlled M01 run with the actual SDL media consumer and the exact MPG123
backend now reaches the real Combat request at frame7086/story10600 through
ordinary directional input (5077 waypoint frames). The request targets
M01/combatWorld with two MonsterId2501 entries. The controlled Combat Entry
callback intentionally stops there: actual battle is still not implemented.
The previous route stalled at a wall; the corrected route supersedes that
navigation boundary without changing collision or assigning actor transforms.
Android's latest matching run remains the historical1889 receipt below.

Switch0.3.6 is built but the device is offline and has not received it. The
claimed Q01 full-environment-copy hotspot was disproven (its distance layers
already had empty UV appearance); do not deploy historical0.3.5 as the fix.
The last0.3.2 hardware60FPS gate failed. Original-format Inventory and complete
post-Inventory payload through EOF pass75 original-save byte checks. Raw
four-role records plus Role/HostServer pairs/forbidden/InTeam owner restoration
also pass75 canonical saves; equipment, external setter effects and UI restore
remain open. SDK-referenced CombatCamera and actual librw consumer tests pass,
but the complete application Combat camera/Start/frame composition is not bound;
full restore/UI and playable Combat remain incomplete. See
[device evidence](../history/switch/PLAYABILITY_20261110.md).

Root verification artifacts: `maze-real-mpg123-036/composition.json`,
`actual-media-receipt.json`, `player-manager-suffix-original75.log`, and
`monster-reentry-latest.log` in
`H:/PAL4/artifacts/switch-librw-test-20261110/`. The latter confirms actual M01
hide/show, native graphics/collision restoration and failed-entry rollback.
SDL used dummy audio output: timing transport and request progression are
verified, physical sound and whole normal-route battle acceptance are not.

## Historical dual-platform maze frontier (2026-11-10)

Original HW_TH03.1 now completes through the shared nested object/tasks. Linux
and Android controlled continuations agree at story10600, func2002 instruction1889:
monster script re-entry is not bound. Both report4938 draws,32 dialogue records,
64 confirmations and2929 movement records; no battle request. Full HW contracts
retire in167 updates with byte-identical receipts. Latest independent child queue
render correction still needs GPU rerun. See [EFFECT_NESTED.md](EFFECT_NESTED.md).
The1456 boundary below is historical. Normal NewGame, playable battle, complete
chapter and Switch-device acceptance remain open.

## Embedded effect dependency (2026-11-10)

Shared effect RotateTask now reaches actual Cylinder rotation/model matrices.
Original embedded H_TH03 (10 objects/35 tasks) completes in140 updates on Linux
and Android with byte-identical traces. This independently validates the child;
outer EffectObject/PlayEffect/StopEffect/Message/target/render binding remains
required. Instruction1456 and playable battle remain unaccepted. See
[EFFECT_ROTATE.md](EFFECT_ROTATE.md).

## Latest script-player effect binding (2026-11-10)

Service139 now reuses the PC/shared callback and original positioned creation.
Linux/Android H_078 callback/lifecycle contracts match. The original dotted
HW_TH03.1 name is now read directly from CPK, but its actual call fails on nested
EffectObject, with PlayEffect/StopEffect/Message tasks also required. Instruction
1456 remains unaccepted; no battle request or normal-route acceptance. See
[SCRIPT_WORLD_EFFECTS.md](SCRIPT_WORLD_EFFECTS.md).

## Latest duplicate-instance repair (2026-11-10)

Original H_080 now activates four distinct instances from two templates, retaining
independent task state and cleanup. Linux/Android isolated reports match. Linux/Android
maze continuations agree and reach func2002 instruction1456 (4432 draws,26 dialogues):
unbound service139, giEffectPlayWithPlayer. No battle request or normal-route
acceptance. The989 boundary below is historical. See [EFFECT_INSTANCES.md](EFFECT_INSTANCES.md).

## Latest PositionTask integration (2026-11-10)

Original H_078 now completes through shared PositionTask/Gom scheduling and real
Billboard/librw transforms. Linux and Android isolated receipts match byte for
byte (57 updates, two moving objects, six independent effect-range draws).
Four shared contracts and seven Switch/seven ARM64 syntax checks pass. Linux/Android
maze continuations agree and advance to func2002 instruction989: Jeffect003/H_080 duplicate
template-instance reference fails, with4011 draws and20 dialogue records. No
battle request, normal-route or Switch acceptance. The705 boundary below is
historical. See [EFFECT_POSITION.md](EFFECT_POSITION.md).

## Latest sound integration and progression (2026-11-10)

Sound3DObject and PlaySound3DTask now reuse the PC/shared implementations with
the real portable sample service. Original H_081 flag0 is the ordinary2D sample
route, not BGM. Its10 objects/35 tasks pass in isolation and the reused SDL PCM
consumer starts and completes WE050 once. Linux/Android maze flow1 now reach
func2002 instruction705, failing on Jeffect002's PositionTask. Both execute3333
draws,17 dialogue records and1324 movement records with matching gameplay receipts.
The actual Jeffect001 scene frame is captured; no battle request has occurred.
See [EFFECT_SOUND.md](EFFECT_SOUND.md) and its final-audit.json for limits and
the next original PositionTask/effect-random integration. No normal-route,
Switch-device or playable-battle acceptance is claimed.

## Historical Billboard integration (2026-11-10)

BillBordObject now reuses the PC/shared configuration, facets and visual facing
logic with original-CPK geometry/textures, actual scene camera and effect draw
consumers. The extra mobile particle lifetime-range rejection was also removed
because original H_081 legitimately uses those ranges. Linux/Android flow3 stop at
the same func2002 instruction529 on Sound3DObject; PlaySound3DTask is another
required original dependency. There is still no complete Jeffect001 frame or
battle request. See [EFFECT_BILLBOARD.md](EFFECT_BILLBOARD.md) and its final audit
for actual cross-platform receipts and limitations. No chapter or Switch-device
acceptance is inferred from the independent visual contracts below.

## Historical Strip integration result (2026-11-10)

Ordinary StripObject is now bound to the shared PC game implementations and real
CPU mesh/GPU consumers. Latest Linux/Android continuations still fail at the same
func2002 instruction529: the next required class is BillBordObject in H_081.
Neither full Jeffect001 playback nor a battle request has passed. The StripObject
failure in the earlier section below is historical. See [EFFECT_STRIP.md](EFFECT_STRIP.md)
and `H:/PAL4/artifacts/switch-strip-object-20261110/final-audit.json` for contracts,
actual isolated GPU draws, cross-platform records and the retained strict backend
image-regression failure. No APK/NRO or Switch acceptance was produced.

## Historical boundary before Strip integration (2026-11-10, maze composition)

The follow-up `switch-first-battle-20261110/position2` emits ordinary turn/forward
inputs from observed position/yaw and naturally triggers M01 func2002. Service249
now uses the existing PC indexed placement algorithm and places player1 at
(-1622,46,1411). Service71 now executes the shared PC player visibility/scene
callbacks against actual animation, shadow, geometry and movement owners.
Linux and Android now also pass service121's actual monster leave/behavior
cleanup and service252's indexed player rotation. Both run3150 draws and
stop at func2002 instruction529: Jeffect001 requires an unbound StripObject
effect factory, before any actual Combat request. Their15 dialogue records,
1141 movement records and actual player/monster scene reports are byte-identical.
See [MONSTER_SCRIPT_VISIBILITY.md](MONSTER_SCRIPT_VISIBILITY.md) and
`H:/PAL4/artifacts/switch-monster-hide-20261110/final-audit.json`. This still uses the
explicit preset-state diagnostic entry and controlled Combat host; it is not
normal-route or battle acceptance. The scene/Combat host composition remains
the application admission requirement.

Latest Linux continuation `m01-final-walk` exits 0: original Q01 func1006 raw
CSB caller -> original M01 entry -> story10400 -> tutorial17 completion ->
player unlock -> 180 ordinary-input frames, with 120 position-changing frames.
The 2189 scene draws include real eight-monster gameplay updates. This remains
an isolated preset-state entry with a controlled Combat host, NOT a normal
NewGame route or playable battle. Android emulator127.0.0.1:5573 has now
executed the same offscreen800x600 continuation and exited0 with identical
2188/2189 update-index/draw counts, eight actors, 24 confirmations, story10400
and 180 walk / 120 moving frames. All180 walking records and12 dialogue
records are byte-identical across providers. See `android-final-walk/` and
`final-audit.json` in the evidence root. This is not original-PC equivalence.

Service181 (giShowSignpost) now invokes the actual ArenaSkillState second array
through the existing PC ScriptArenaSkillState/522190 algorithm. The original
empty-array return is preserved without clearing or replacing the real array;
nonempty clump/effect operations still require their owning services.

The isolated original-CPK M01 diagnostic now loads all eight actual monster
actors through ChapterHost and reaches the first original dialogue after 410
updates / 411 draws. `m01-readback` exits 0 and captures the actual 800x600 scene
inside its active render frame. Evidence:
`H:/PAL4/artifacts/switch-maze-gameplay-20261110/m01-readback/`.
This diagnostic supplies a controlled Combat host and a direct diagnostic load
request; it is NOT normal-route, UI, playable-battle or Switch acceptance.

ChapterMonsterGameplay now composes real monster identities, movement,
collision callbacks, script interactions and lifecycle, with separate scratch
and encounter request documents. Populated scenes still require a registered
real Combat host. The application does not yet bind that provider. Earlier
statements below that no populated owner can be composed are historical;
the normal-route failure remains unaccepted until actual Combat composition.

The original type-2 arena branch preserves the current leader while still
entering/binding players; it is not a no-player scene. ChapterHost now reuses
the existing shared selection/transition behavior for M01 type 2 and permits
its real free-movement owner. Original branch evidence is retained in
`switch-maze-gameplay-20261110/type2-ida-bytes.json`.

Current priority, set by the user on 2026-11-10: playable on Switch from New
Game through leaving Qingluan Peak, including Shichenxi Cave story and battle.
The user further prioritized maze navigation, monster interaction and battles
inside the maze. The populated M01 load boundary is therefore the immediate
critical path, followed by actual battle entry/operations/results/return to maze.

Combat script routing has since been connected to actual ChapterHost GameServices
using the existing PC queue/configuration/Start implementations; see
[CHAPTER_COMBAT_SCRIPTS.md](CHAPTER_COMBAT_SCRIPTS.md). This removes that separate
missing script route. Actual populated M01 admission and registered Combat state
remain incomplete; none of the route-failure receipts below is reclassified.
Retain librw and direct original-CPK loading. Existing UI is integrated from its
owner branch; this task does not rewrite it. Upper gameplay interfaces remain
independent of platform graphics APIs. Do not introduce shipped Windows DLLs.

## Admission order

1. Run normal inputs through the real CSB flow on the existing Linux/Android
   diagnostic environment. Fix the first actual progression failure.
2. Cover direction input, collision, interaction, cave entry, battle entry,
   player operations, result handling and return to story through the endpoint.
3. Integrate the actual Switch presentation/input/media composition and build
   NRO only after that chapter flow passes, unless explicitly requested sooner.
4. Verify the same route on Switch with functional UI, audio, controls and
   bounded memory/loading/frame stalls. A diagnostic script that retires media
   tokens and confirms dialogue is not a playable-device acceptance.

Do not delay this sequence for subtle pixel differences or additional context
recovery coverage. Preserve failed fidelity tests and fix rendering defects
that prevent seeing or interacting with required content. Do not fake progress
by teleporting, changing story state, calling scene CSBs directly, disabling
collision or replacing nonempty gameplay collections with empty ones.

## Historical route investigation (superseded by executed cave-entry attempt)

The normal-input diagnostic has completed original NewGame, unlocked Q01,
entered the house through its real event, selected the bow through normal
confirmation, completed func2002 and returned to Q01/story10300. SDL/Android
bow-route reports match. See MAINLINE_POST_WALK_INPUT.md for the receipts.

The next task is reaching the cave entrance through actual movement. Earlier
routes hit a wall that also stops the matched SDK; stopping there does not
prove a collision defect. Two preceding correction queries differ from the
SDK and remain recorded in WALL_COLLISION_ISOLATION.md. A proposed private
Atomic SPHERE extension is not implemented or implicitly authorized by the
new priority. A valid route can be investigated without changing that layer.

The diagnostic's optional `--waypoints FILE` follows a bounded post-walk input
plan with at most 6000 observed-state steering frames. Each waypoint is an X/Z
hint; the driver only emits ordinary turn/forward buttons from observed player
position/yaw. Actual collision, floor selection, controller and EVF/CSB owners
decide motion and scene entry. No waypoint is assigned to the player transform.
Route planning outputs are test artifacts, not runtime assets or game caches.
The mode records every requested input and stops on scene change, completion,
budget or real error. None of those labels alone proves chapter completion.

New route evidence belongs to
`H:/PAL4/artifacts/switch-chapter-playable-20261110/`.
No cave/battle or Switch device acceptance is claimed without execution receipts.

## Actual cave-entry attempt (2026-11-10)

`sdl-cave-route1` completed the existing 1342-frame bow input prefix with every
parsed navigation/interaction record identical to the prior accepted capture.
The additional ordinary-input route goes north around the real walls, then
west and south to the cave. At step 7918, near (-2304.36572,-110.123169,
-1433.12781), the original Q01 func1006 called service 65 to load M01/1 at
story10300. No collision, actor transform, script or story override was used.

The actual endpoint is still a failure: ValidateArenaGameplaySupport rejects
the populated M01 scene because ChapterHost has not composed collision events,
activity lifecycle, controller frame and Combat state services. Diagnostic exit
0 only means boundary.json was saved. It does not mean cave loading succeeded.
This supersedes routing uncertainty as the immediate mainline task.

The next production work must compose the existing ChapterMonsterSceneOwner,
MonsterPlayerView, MonsterSceneGameplay, MonsterSceneLifecycle, collision/
interaction callbacks and real state/Combat owners into ChapterHost. Reuse the
shared game implementations. The loader guard stays until the actual owners
are bound; empty groups or throw-only replacement services do not satisfy it.

Android emulator 127.0.0.1:5573 completed the same offscreen 800x600 route in
`android-cave-route1`. Both native processes terminated with exit0 while the
mainline endpoint remained the explicit load failure. All 180 initial walking
records, 3271 completed post-walk records, 1930 requested waypoint inputs,
post-walk movement reports and dialogue input records match SDL exactly. The
endpoint reports differ only in renderer identity; see cross-platform-route.json.
No original-PC same-input/whole-frame or Switch device acceptance is inferred.

`reach-cave-inputs.txt` preserves all 3272 recorded post-walk inputs as bounded
ordinary button segments. `reach-cave-story-inputs.txt` adds 4000 released frames
to continue the real M01 entry script after gameplay composition is repaired.
Both were decoded with the existing C++ MainlineInputPlan parser and all input
values matched the captured prefix/steering trace exactly. The latter's future
continuation is not an executed success claim. Direction-wrap, release and
malformed-input tests pass. No game APK/NRO or UI migration was produced.
