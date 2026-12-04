# Combat scene rendering slice

`CombatSceneRender` implements both `ICombatSystemFrameRenderer` and
`ICombatSystemFrameServices`. The frame adapter calls `Render(frame)`; that
method reads state from the required current-state owner and enters the shared
`CombatSystemRender::RenderFrame` algorithm, so
the existing ordering remains authoritative:

1. State 0 draws UI then Console and does no world, actor, effect, or debug
   work.
2. States above 6 do no drawing.
3. States 1 through 6 query the real inactive-mode owner. If active, they draw
   the Combat BSP, environment and actor models, then the delegated real game
   object/effect phase, then actor activity queues. UI, Console, and Debug follow
   in that order. Inactive mode skips the first three phases only.

Before Combat actors are constructed, pass
`CombatSceneRender::CreateActorRenderConsumers` as the Combat model-pool
binding factory. It builds one real `RenderBackend::createActor()` resource for
the original actor, then returns the librw animation and root consumers. The
native animation consumer is created before `ActorPlayback`; consequently
`SampleFrames` forwards dirty poses to the actual original-ANM resource path
instead of selecting the CPU-only fallback. Both closures retain the same
renderer while a child is checked out or cached. The provider keeps weak lookup
entries only, so evicting the child releases its GPU owner without a side
registry leak.

World activation uses the `CombatWorldScene` published by the provided owner
callback. `ICombatWorldSceneRenderOwner::PrepareWorld` is called by Combat
Start after constructing that scene and before actor creation; it builds the
borrowed `World()` and each loaded environment mesh through the current
backend, and requires the backend's
original BSP `SceneWorldRenderer`. Build and retirement occur while the device
is current and idle. A missing BSP renderer or graphics owner throws; there is
no flattened geometry or empty-success path. `ReleaseWorld` is required after
the last model leaves and before the borrowed world lease is released.

After the actual CombatCamera owner updates its pose, the frame adapter calls
`PrepareFrameCamera()` before `RenderDevice::beginFrame`; this is required by
librw's idle-camera contract. The world phase checks that prepared active pose
and renders the real world/environment resources. The world phase visits the
bound first-roster Player and Monster owners, validates their
published positions, asks each real `ActorPlayback` to publish its current
dirty pose, and draws the built ActorRenderer. Combat model `SetPosition` owns
root reconstruction through the same actual native root consumer before the
draw phase; the renderer does not overwrite or sample root state while drawing.
Owned Player child resources are then offered that same sampled body pose. The
production hand owner resolves the requested left/right weapon hook frame and
composes it with the actual body instance transform returned by the native root
consumer, then submits its owned original PALWeapon ActorRenderer after the body.
Environment Atomics use the scene+196 queue; body and hands use scene+212.
The world phase flushes 212 then 196 before entering model slot36. The outer
actor phase requires a separately bound actual activity owner. Queue bindings
are invalidated when models leave and pending commands are cleared on failure.
Render does not advance camera or animation time.

`IntersectActorLine(parent, start, end)` resolves the logical active Combat
parent token to that same private native renderer and calls its original DFF
line query. It rejects zero, foreign, and retired parents and returns only the
portable optional hit result.

## Required owners outside this slice

- Combat Start must inject the animation/root binding factory before playback
  construction. Callbackless legacy `CombatModelPool` tests may retain their
  CPU path, but the production Combat pool must require the native factory.
- The frame/update owner must initialize, activate, and update
  `CombatCameraProvider`; Render only consumes its already-current pose.
- A real `ICombatSystemFrameServices` owner remains mandatory for inactive
  state, Combat game-object/effect drawing, UI, Console, and Debug. These are
  forwarded phase by phase and are never replaced with no-ops.
- Combat shadow resources/projection are not part of this provider. The
  original water resource is also not bound by `CombatWorldScene` yet; that
  owner currently rejects a present water DFF during world creation.
- `CombatActorResource` initializes the shared 92-word pose before animation,
  verifies original UVA absence, loads any original shadow and delegates body
  and slot36 to shared resource/shadow owners. Scene activation binds and
  enables that resource; the caller must bind actual shadow settings and run
  resource updates before the corresponding animation advances. Non-unit
  canonical scaling rejects. These changes have not yet passed the original
  Combat-frame GPU contract.
- Sky is drawn after actor bodies and before the queue drains. Water remains
  explicitly unbound, as do embedded debug skeleton and equipment effects.
  The actor activity callback must be supplied by the real activity owner.
- State Entry/Start/update/Leave and the outer RenderDevice Begin/End frame
  lifecycle stay with the existing Combat state and frame adapters.

`combat_scene_render_contract_tests` verifies shared state-0 delegation without
touching the device or active-world owner. The separate
`combat_scene_render_librw_integration` target constructs the original M01
world lease, actual active Player and two MonsterId 2501 actors. Monster draw
classification follows the registry kind and checks the actual `MA_MODEL`
record rather than assuming the database ID is the model name. It then captures the
real World-only and World+Actors passes, including owned Player hand attachments,
on an 800x600 offscreen target. It saves
both unscaled PPM images and their absolute RGB difference, and requires
original pose/root callback activity. That test deliberately does not call the
whole `RenderFrame`, because Effects, UI, Console, Debug and inactive-state
owners are separate integration dependencies; its success cannot be presented
as a complete playable Combat frame. It also does not close the remaining
slot-52/36 actor render, animation queue, equipment effects, or shadow work listed above.
