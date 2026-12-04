# Shadow activation: actual creating owner and call order

2026-11-12 Combat transition frame: original `Game_RenderFrame` 0x5C7F30
compares the active state object before and after Update and skips rendering
and presentation when it changes. The chapter frame result carries this
decision to the SDL and Switch loops; the next accepted frame updates the new
state with its actual elapsed time before rendering. Actor resource guards and
shadow activation remain unchanged. Android uses GLSurfaceView's implicit
swap and does not yet compose Combat; this presentation boundary is not
validated there.

The SDL Combat factory binds the same live `ChapterHost::shadow_ground` used
by Scene player and NPC projection, and unbinds it before renderer retirement.
The ordinary battle route must still validate the actual projection and return.

The SDL Combat console also routes the original `0x540440` Stunt name hint
through the shared hint algorithm and the live Combat hint window. The typed
Stats payload and active Stunt task record are validated before reading the
record text. Other unbound console callbacks remain errors.

The original dispatch evidence was checked in the active EXE/IDA database:

- WinMain 0x40B700 calls the admitted-frame callback at 0x40BB11;
  initialization 0x5C7E30 installs Game_RenderFrame.
- Game_RenderFrame 0x5C7F30 saves PALGameIV+396 before vtable+12 Update
  (0x5C7F8A..0x5C7FB2), then compares that same state object with the current
  one (0x5C7FB5..0x5C7FC0). It calls vtable+8 Render at 0x5C8059 only if equal.
  Reentering the same registered object therefore keeps rendering admitted.
- The next admitted Combat update is 0x58AFD0 -> 0x575F40. Phase 1..5 invokes
  actor data at 0x5760C3 -> 0x529A90, including both original Player/Monster
  collections and their actor activities with the actual elapsed delta,
  before Combat Render 0x58AF80. Generic Scene GOM updates are a different
  path and cannot substitute for this roster update.

The shared `Pal4GameFrameRenderer::Render` already preserves this object
comparison. `ChapterStateRegistry::UpdateFrame` applies that policy to the
actual registered IChapterState identity; it does not add a zero-delta update,
invent a transition counter, or mark an actor resource updated by hand. The
ordinary failure log is
`H:/PAL4/artifacts/combat-mainline-20261111/ordinary-player-firstthrow-20261112.log`.

2026-11-09 source/caller review. The ordinary mask/query/GPU components pass
their separately recorded gates, but `ActorShadowMask::Render` and
`ProjectGround` alone do not implement chapter resource activation. This review
records existing shared PC policy and real adapter consumers before changing
chapter dispatch. It does not claim a new original full-frame trace.

## Existing shared policy to reuse

| Shared owner/call | Original behavior | Portable integration boundary |
| --- | --- | --- |
|`GameResourceManager::RenderCamera`|Requires real shadow/light, stores enabled flag, cleans old camera, initializes and immediately renders its mask|Resource entry/enable/disable, not every main draw|
|`GameResourceManager::UpdateAndRenderClump`|Requires loaded resource and appropriate prior frustum state; updates UV schema and then mask|Actual resource-frame service|
|`ActorInstanceAnimation::Update`|Resource update/mask precedes interpolator advance and bounds update|Preserve previous/current pose and bounds timing|
|`GameResourceManager::RenderClump2`|Loaded/mode/frustum and shadow enabled/light/clump gates, then `RenderCameraRaw`|Separate character camera/projection pass|
|`PlayerManagerOperations::ProcessPlayerUpdates`|Visits active slots in original order via slot0x24|Actual player collection, not only the selected leader|
|`GameWorldFrameProcessor::Process`|Player/NPC camera passes can occur before the world pass for the original scene-state condition, and after world EndFrame before effects|Reuse original full frame phase policy|

The world's BeginFrame/EndFrame in this shared processor apply/clear fog in the
native adapter. They are not the platform present/swap boundary. Inserting
projection after `ChapterSceneRenderer::EndFrame` would be wrong: that portable
method really ends/presents the GPU frame.

The matching native adapters already route these operations through actual
owners: `actor_shadow_binding_native.cpp`, `actor_instance_update_native.cpp`,
`actor_instance_render_native.cpp`, `player_scene_frame_native.cpp` and
`game_world_scene_frame_native.cpp`. Reuse shared game policy and implement the
typed service boundary, rather than copying native pointer registries/layouts
or creating a second algorithm for the render gates.

## Current portable gaps

`DrawChapterSceneModels` currently uses the shared character body dispatcher,
scene tail and effects. It does not implement the separate player/NPC camera
passes. The player logical roster does not own a native-style borrowed shadow
manager; the actual graphics/resource owner must be introduced and connected
to its existing animation/root producer, rather than an unused mirror state.

Monster `ActorResourceFrame` deliberately rejects UVA and shadow resources.
Its creating loader also calls `RequireStaticActorResources`; removing just
that rejection would let the shared frame path silently skip missing resources.
Both loading/ownership and the frame service must be wired together before that
guard changes. Main-player/NPC resource lifetimes and context checkpoints are
separate from this monster-only adapter and must not be conflated.

The real Q01 probe deliberately supplied observed original local/world sphere
inputs. A chapter owner must consume its actual resource/bounds producer at the
correct phase; it must not reconstruct a world sphere from the latest draw root
and assume equivalence. Likewise it must borrow the main actor's real pose
without advancing or resampling it while rendering a shadow.

## Required activation evidence

Use the actual created owner to verify enable/re-enable/disable cleanup, shared
resource-frame timing, canonical pose/bounds sources, both conditional camera
pass positions, active-player/NPC order, frustum gates and normal scene exit.
Then exercise real GPU resource retirement/recreation, including active mask
owners and the existing complete Frame checkpoint. Uncoordinated shadows must
remain rejected by checkpoint/abandon paths; an ordinary actor-only checkpoint
must not claim to restore their light/camera/texture state.

This is implementation work still outstanding, not another permission request.
The BOX extension is already authorized. UI remains outside this branch's scope;
Apple hardware validation remains deferred and no NRO is required at this stage.

2026-11-09 NPC root integration: the default NPC path now owns and updates its
actual canonical resource prefix before animation selection, with checkpoint
adoption and real position/rotation event consumers. See
[NPC canonical resource integration](NPC_CANONICAL_RESOURCE.md). This resolves
the NPC root-storage prerequisite; camera activation, full loader services,
animation-frame bounds policy and player ownership remain separate open work.


2026-11-09 resource integration update: the actual portable shadow owner now has
a canonical shared GameResourceManager adapter and an independent original-style
auxiliary camera. Enable/update/render/disable and rollback are exercised with
real CPK/BSP/GPU data. The main chapter dispatch and full-frame admission remain
open; see [resource binding](SHADOW_RESOURCE_BINDING.md) for evidence and limits.


Follow-up: a non-owning shared92-word resource view now accepts an actual
BaseObjectState prefix, and the shadow pose source reads the actual leased actor
producer without resampling. The monster resource-frame copy/copy-back is removed.
This resolves storage/pose prerequisites, not the remaining creation, bounds,
UV ownership, frame-phase or checkpoint integration listed above.


2026-11-09 actual bounds follow-up: original source-Clump queries now consume
real geometry/Frames through shared game bounds policies. SDK/SDL/EGL/Android
match28 controlled cases and560 output words;16 initialized fields also match
the live original resource. Cached-versus-fresh query timing remains explicit.
See [actual resource bounds](ACTOR_RESOURCE_BOUNDS.md); default chapter shadow
activation and cached per-frame bounds updates remain separate integration work.
