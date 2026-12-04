# Persistent actor world handoff

The shared resource owner and shadow binding now expose an explicit
`RebindWorld` boundary for a persistent actor. This is a renderer ownership
capability, not a new game transition algorithm. PlayerRoster/chapter loading
now uses this capability; see [player owner](PLAYER_CANONICAL_RESOURCE.md) for
the actual wiring and remaining original scene/main-frame gates.

## Ordering and ownership

The caller must perform the actual old-world leave and camera-disable events
before handoff. `SceneObjectResource::RebindWorld` rejects a retired, prepared,
uninitialized, rendering or still-attached owner, including attachments not
represented by its own handle. It verifies the current actor/device is idle
before changing either reference. A null/abandoned world or zero world identity
is rejected. `ActorShadowBinding::RebindWorld` separately rejects an enabled
camera, failed/closed/busy binding or a device that forbids resource changes.

After validation, the shadow binding replaces only its actual world reference
and caller-issued world identity. The resource owner then replaces its world
reference. No native graphics types enter the public interface. The next
`EnterWorld` and camera enable are explicit caller events; handoff does not
replay them, synchronize Frames, change canonical words, resample animation,
rebuild the main/shadow Clumps, recreate lights, or allocate cameras/rasters.
Projection uses the destination world's existing BOX query implementation.

The canonical92-word storage must still outlive the resource. The world-handoff
interface borrows that storage. The player owner now retains one shared canonical
allocation and pose producer, routes setters/leader copying through the shared
resource policy and updates resource/mask state before animation. Existing NPC
storage still belongs to its actual scene object owner.

## Verification

`shadow_binding_contract.h`, used by the SDL, native EGL and Android standalone
helpers, builds two distinct BSP resources from the same original Q01 CPK input.
This holds geometry constant while checking which world actually receives the
query. The binding tests require zero old-world queries after handoff, one
destination query,93 projection vertices, unchanged canonical/native/root
state, no resource allocation or pose event during handoff, exact reactivated
mask pixels and exact800x600 projection pixels.

A second fixture uses an actual constructed BaseObject resource prefix and
`BindSceneObjectResource`, original position/rotation events, real world
entry/leave and real shadow-camera entry/leave. It checks destination membership,
unchanged canonical/native/model state and rejection of still-attached,
camera-active, frame-active, null-world and zero-identity transfers. Destruction
must return the borrowed shadow words and light. Existing rollback, pose-update,
resource body gates and projection checks remain active.

Evidence: `H:/PAL4/artifacts/librw-original-targets-20261107/shadow-world-handoff-20261109`.
Every image comparison uses the existing strict RGBA comparator, unscaled pairs
and absolute RGB differences. Same-provider equivalence does not resolve the
historical Android/desktop raster differences or prove original whole-frame
acceptance. Active-shadow checkpoints, original fog shading/full frame services and
complete original player scene callbacks remain open. No game package is required by these
standalone diagnostics.

The shared player/NPC shadow-phase placement is now connected separately; see
[chapter shadow phases](CHAPTER_SHADOW_PASSES.md). Its component evidence does
not establish original complete-frame or cross-driver image equivalence.

Completed run: SDL/offscreen, native EGL/surfaceless and Android x86_64
SwiftShader all passed both handoff fixtures and the existing binding contract.
All51 same-provider RGBA comparisons are exact (45 prior captures plus six
handoff mask/projection pairs). The two changed production sources pass both
Switch and Android ARM64 syntax checks; the CPU-only public-header target also
passes. These are component gates, not a player/chapter completion result.
