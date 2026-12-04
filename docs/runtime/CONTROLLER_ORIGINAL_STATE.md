# Portable controller original state

`ActorController::OriginalState()` exposes the controller-owned persistent
`PalActorControlState`. Reset operates on that same object. Initialization,
actor selection, input updates and movement tuning synchronize their mapped
fields; the selected actor value is a portable index-plus-one token, not an
original process address. Other words must not be assumed fully populated.

Words 183 and 184 are independent gates in the original monster combat
callback 0x5A9530. Word 183 is the selected dispatch subobject; word 184 is
the invincibility flag and word 185 its remaining float time. Neither is
derived from controller enabled state or movement activity. The original
0x423D90 input reset clears word 183; 0x423E50 does not.

`SelectOriginalDispatch`, `EnableOriginalInvincibility` and `AdvanceOriginalFrame`
call the shared original implementations on this same owner. The frame calls
dispatch itself; do not separately select and advance during the same frame.
`ControllerInvincibility` binds the effect to the scene `EffectPlayback` and
requires the actual player position. The frame runtime must forward its effect
callbacks to the adapter and provide the actual actor position each frame.
Reset services must forward active/stop and refresh calls to the adapter;
enabled reset recreates an active effect with the remaining duration, while
disabled reset stops it. Clear before direct controller shutdown or destroying
playback. The frame only runs when the original actor, enabled,
arena-mode, console and camera gates permit it; expiry is not a wall clock.

`ChapterHost` owns the adapter alongside its actual `EffectPlayback`.
`ChapterInvincibilityEffectActive`, `StopChapterInvincibilityEffect` and
`RefreshChapterInvincibility` provide reset-service callbacks, and
`ClearChapterInvincibility` must run before clearing playback. Refresh reads
the selected player's current position. These helpers do not produce an
escape-return event or advance the original frame.

`ChapterHost` ResetServices now forwards all three invincibility callbacks to
those helpers, and both scene replacement and StopGame clear the adapter before
clearing/destroying playback. A host regression owns a real EffectPlayback with
a synthetic cylinder and confirms StopGame releases it before controller
shutdown. Linux and Android emulator synthetic contracts pass. The wave14
original `effect.cpk` test now explicitly fails: INVINCIBLE's first emitter
uses a collection billboard path, whose visual/quad, camera and matching math
services are not bound. Do not describe the generated cylinder fixture as
retail invincibility acceptance. The escape-return producer also remains open.

The original climb producer is `GobClimb::BeginMotionFromConfig` (0x59B980),
which reads the two configured endpoints and calls 0x4264C0. Type-4 scene
objects can now dispatch that producer through `SceneObjects::BindClimbMotion`.
`ChapterControllerMotion` runs the shared 0x4223C0/0x422140 motion on the
controller's persistent words 165-182; 0x4264C0 sets word 183 to the portable
subobject token 0x294. Initialization and the 0x423D90 reset construct/reset
that same span. PlayerWalks exposes its existing per-player SurfaceMotion so
controller motion and script walks use one collision actor and one frame step.
Retail vtable 0x84A064 slots +0x20/+0x24 resolve to 0x604D00 AddVelocity and
0x604D10 SetSpeed, respectively. The actor +160 vector is rotation; the
climb's stored heading replaces its Y component. These addresses classify as
`OWNERSHIP_REVIEW_REQUIRED`.

This path is not yet bound by ChapterHost. Its motion owner requires an
`IChapterControllerMotionMath` implementation of public `RwV3dNormalize`;
the Android compatibility boundary is still awaiting the user's decision.
No portable substitute is selected. The bound owner must outlive SceneObjects,
be unbound before scene teardown, and be advanced once after PlayerWalks when
the selected token is 0x294. Actor transform fallback for climb heading uses
the existing Euler-derived portable clump matrix and is not SDK parity proof.
The full 0x424750 frame, jump/database branch and escape-return producer remain
open; no encounter gate can be removed on the basis of this partial path.
An isolated Linux chapter-host fixture exercises near-end pathing on the same
PlayerWalks owner, C04 heading, climb completion, HUD/monster state and word183
clear. Its normalizer is test-only and does not verify RenderWare precision.
Separate fixtures cover the real SceneInteraction -> type-4 configuration
dispatch and absent/mirrored climb endpoints; retail scene loading is untested.

These entrypoints alone do not bind the portable host. The host must call the
frame in the original order and provide camera, interaction, motion, database,
animation and effect services, and the world-state escape-return producer must
call `ControllerInvincibility::Enable`. Zero values do not establish gate
completeness. Portable free movement currently dispatches directly to the
player and has no motion runtime/collision adapter; executing both movement
paths would duplicate movement.

The ordinary free and event movement consumers now enter the shared input
component `ProcessInput` with the persisted words at offset 23 and route its
selected mode to the existing player movement owner. This is the +92 input
component path, not the +660 special motion component or the 0x424750 frame.
Modern gamepad input remains its separate platform adapter.

`AdvanceChapterControllerInput` is the real stock-input component entry used
by `AdvanceChapterFreeControl`: it checks that the component points to this
controller's persistent word 23 and that the actor is its selected player,
then consumes DirectionInput and delegates once to PlayerFreeMovement. A
future `IPalActorControlFrameRuntime::AdvanceComponent` can call that same
entry, but must replace the current direct `AdvanceChapterFreeControl` call
at `AdvanceChapterHost` rather than execute both. This entry alone does not
bind 0x424750. Stock free control calls the shared scene interaction once on
this same state, with strict state and actor identity checks; pointer/ray
services and complete 0x424EC0 dispatch remain unbound. Mode-switch and UI timers, database and
special dispatch/bind, camera follow/drag and idle-dialog ownership must be
supplied by their real owners before switching the host to the full frame.

The status lifecycle tick now runs from free control when the real arena ready
flag, selected enabled controller and camera are present. Its effect owner is
bound to EffectPlayback for liveness, position and UpdateContent. Mode restore
uses the shared 0x4240C0 algorithm and the actual reset/flash services; portrait
refresh calls the registered ChapterSceneHudUi owner and shared 0x479800 movement
display. Missing HUD or damage services fail explicitly.
The shared leading invincibility block of 424750 is now exposed independently
and called once before status/UI from this same gated host path. It updates
the actual effect position while time remains and clears flag/time/handle at
expiry; the complete frame uses the same block. The console visibility gate is now read from the actual ChapterHost console
owner. Arena/full-frame orchestration, host modal ordering and the retail
billboard visual owner remain incomplete, so this is a partial producer,
not complete frame ordering or arithmetic parity.

The existing ChapterHost free-control entry now also invokes shared 0x426D10
after the status tick under the same partial gates. The original mode word 202
is persistent controller state: values outside 1..3 return immediately; modes
1..3 require the still-unbound status dialog and damage owners and fail
explicitly. The following HUD gate reads the real portrait F6 byte via its
registered owner. 4C02E0 is a pointer-down flag, not a portrait countdown.
The console owner reuses shared 418FA0 construction and 419120 empty-history
cleanup; System/Help Entry writes the same visibility word. Dynamic command
input/history/rendering remain unbound; the undefined construction stack byte
is an explicit portable argument, not an asserted original value.

The HUD owner persists across scene UI resets. Android prepares the actual CEGUI
portrait after BeginNewGame and before advancing its script; 477C70/477860/4BD320
identify original portrait registration and 51B270 preserves it across arena
release. An unavailable portable HUD is not treated as an absent original frame.

ChapterHost samples digital direction input once per advancing frame before
modal returns. DirectionInput owns the shared input manager's key state and
timing records, and the stock input component consumes their mode/count.
Press state 2 is not semantic input; hold state 3 and release state 1 are.
Its clock accumulates game-frame delta from a nonzero origin for deterministic
debug stepping, rather than reading the original process's wall clock. The
four direction buttons are the current supported raw-input subset; other keys
and mouse input are not provided by this owner. Frozen retained frames do not
call AdvanceChapterHost and therefore do not sample.

Discrete movement diagnostics expose raw forward, normalized direction and
ground input/output as float bit patterns. The portable forward matrix is
currently reconstructed from actor Euler angles, and normalization uses host
sqrt/division. Original 0x4276B0 reads the actual actor clump transform and
calls RenderWare RwV3dNormalize, whose SDK lookup approximation differs from
sqrt (see `docs/research/third_party/renderware/ordered_75dd90.md`). These are
unresolved library/transform boundaries, not evidence of bitwise parity.

Ownership classification for 0x423D90, 0x423E50, 0x424750, 0x424EC0,
0x4265F0 and 0x5A9530 remains `OWNERSHIP_REVIEW_REQUIRED`.
