# Stored morph targets and actual8452 admission

2026-11-09. The first native8452 integration required exactly one geometry morph
target on bind and checkpoint restore. This rejected actual Q01 GOB entry before
any frame could render. N01 and the earlier single-target fixtures missed it.
This is a production regression correction, not new dynamic morph support.

## Original and library evidence

The actual original process71872 remains at its held Q01 point. Read-only
inspection of19 Atomics in title01/02, entrance0/1/2, item101 and tip01..04 finds
31/47/71 stored targets. Every original Atomic has startMorphTarget=endMorphTarget=0,
position0, and interpolator flag bit2 clear. Flags0/1 must not be conflated with
active sphere resynchronization. Every local sphere equals the actual first
RpMorphTarget sphere and the earlier held observation, with repeated reads exact.

The existing librw Atomic::setGeometry initializes from morphTargets[0]. GL3
instancing also reads that target's positions/normals. The current native
resource exposes HAnim animation but no Atomic morph-animation producer. Thus
extra immutable targets alone do not invalidate its supported base-target path.
The shared8452 game callback is unchanged: it reads cached Atomic sphere and
only asks for resynchronization when bit2 is set.

## Correction and boundaries

Binding and restore now require an actual geometry with at least one target,
using the same validation routine. They retain the original cached Atomic
sphere, compatible world transform, actual camera test and saved render chain.
Missing base geometry fails before state mutation and names the Atomic index.
No geometry, target, sphere, callback result or original process state is
overwritten to satisfy comparison. No new RenderWare morph algorithm is added.

Dynamic morph producer/dirty-sphere interpolation remains unsupported; this
change does not claim to play all morph targets or preserve an original dynamic
interpolator in checkpoints. Such a producer must be implemented and validated
at its real game call sites before enabling that behavior.

## Verification

Evidence root: `H:/PAL4/artifacts/librw-original-targets-20261107/original-frame-alignment-20261109/`.
`native-world` and `native-diagnostic` preserve pre-fix failures. The fixed native
contract uses47 stored targets, with a deliberately huge unused target sphere,
and checks cached-sphere classification, exact restore and missing-base
transactional rejection. Existing outside/continuation/cache/lifetime tests stay.

The real CPK/SceneObjects/ChapterSceneRenderer Q01 replay now enters and draws
18 objects.27 cached local spheres exactly match original observations. Strict
original comparison retains all14,381 memberships/spheres/order,120 geometry
and301 environment queue entries/keys/input order/callback order, plus126
player draw identities. The actual actor GPU callback and normal ChapterHost
handoff contracts pass. Android validation uses a rebuilt/readback-verified APK
and normal original-CSB new game. It reached Q01 after25 dialogues and one
visually confirmed tutorial click, enabled the controller, and stayed in the same
process. Observation windows expired twice; continuation read the same process
and prior input journals without replaying confirmations or restarting the game.

Actual Android EGL1→2 recreation in paused Q01 preserved gameplay and pixels
exactly, then completed a real single step. Network pose capture after restoration
contains37 actual arena actor checkpoints, including the stored-multi-target
entrances, signs, item101 and tip models. The inactive entrances retain saved
callback identity; active item101/title01 retain inside classifications. GPU
readback is800×600 with126 recorded actor draws, exact binary transfer and no
repeated pose command. CPU snapshot and requested next GPU frame are diagnostic,
not a claim of same-simulation-frame or original whole-frame equivalence.

The original image pair is diagnostic: existing screenshot HUD/shadow/effect and
other composition are not fully reproduced by the standalone resource fixture.
No masking, registration or tolerance is applied. Original capture1109 was posted
once but remained pending at the held point; it was not resent and the reference
was not advanced to force capture. Full-frame/117-pixel gates remain open. No UI
migration, Switch NRO build or Apple validation is claimed.
