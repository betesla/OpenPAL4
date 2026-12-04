# NPC canonical resource ownership

Follow-up: [default NPC shadow ownership](NPC_SHADOW_OWNER.md) connects original
auxiliary assets, entry/leave camera lifetime, cached body visibility and resource
updates before animation. Active-shadow restoration remains explicitly rejected.

2026-11-09. The actual `SceneNpcs::Object::base` now owns the resource fields
used by NPC position and rotation events. The default production world factory
returns the existing BoundResource, which attaches ActorResourcePose to that
object's first92 words and its one existing root producer. No second manager,
copied resource mirror or graphics API is introduced into SceneNpcs.

## Construction and actual consumers

GameResourceFrameView::Construct contains the previous shared construction body;
GameResourceManager::Construct delegates and preserves its owning return value.
The body comparison against HEAD passes after removing only that return and
whitespace. Existing field/destruction tests pass. A canonical subspan test
also verifies both adjacent sentinel words and untouched constructor fields.

SceneNpcs constructs the canonical prefix, records its actual dispatch Clump
identity and original explicit/world submission mode, and builds the main GPU
owner through the existing factory. Initialization queries actual source-Clump
bounds, runs shared FinalizeClumpLoad, then original position and rotation
policies before default animation selection. The original BaseObjectActivity
LoadClump call supplies extra-box option0; the NPC prefix retains that default.
The canonical Clump token is the same collection dispatch identity consumed by
game callbacks; native pointers never escape the lower renderer.

SetMotionPosition/SetMotionRotation now update the same canonical fields and
actual root. Rotation retains the previous cached world sphere, exactly as the
shared game policy specifies. MovementRadius reads the actual initialized local
sphere radius at word55. Pose-only fixtures retain their CPU-bound fallback.
Raw SetRoot calls are rejected after binding the canonical actor owner.

## Retirement and restoration

Normal and abandoned graphics retirement release the pose adapter with the
existing producer leases. The BaseObjectState remains alive in the collection.
The restore transaction verifies the complete native checkpoint and cached
model before adopting that same prefix and obtaining its animation consumer.
AdoptRestored only validates/borrows; it does not query LTM, recalculate bounds,
replay position/rotation, or select an animation. Prepared candidates retain
their existing abort/commit world-entry ownership. Failed candidate construction
and reentry remain retryable without partially publishing producers.

Secondary/shadow resources are explicitly rejected by adoption until their
owners can participate in the same transaction. Do not remove that guard merely
because ordinary actor-only checkpoints pass.

## Verification and evidence

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/actor-resource-pose-20261109/`.

- SDL and Android run the actual factory/lifecycle helper on original CPK N01
  (one NPC) and Q01 (four NPCs), default mode1. Original DFF bytes and exact
  position/rotation event records are exported from those actual objects.
- Independent matching SDK replay matches loaded plus resource words40..71:
  33 words per NPC, five NPCs per provider,330 words total. This gate excludes
  animation history and is not original whole-frame acceptance.
- Two complete engine retire/recreate cycles per scene preserve every word of
  the canonical92-word prefixes and the full native actor/frame checkpoints.
  Visible/hidden image equality, failed preparation retry, J01 task continuation,
  actual visibility events, and post-restore root mutations pass.
- Rotation after restoration leaves canonical world sphere words56..59 intact;
  a subsequent position update reaches both actual root and canonical position.
- N01 mode0 world-membership diagnostic still passes as a synthetic caller
  override. It is not the product's scene-NPC submission mode.
- Each image comparison saves an unscaled800x600 pair (1600x600) and absolute
  RGB difference. Test contexts are offscreen and silent, without focus changes.
- Switch four production sources and Android ARM64 five production/helper
  sources pass syntax-only with their actual producer flags. Standalone Android
  helper executables were built/run; no game APK, ELF or NRO was generated.

The full resource loader's UVA/effect ownership, animation resource-frame
updates, full player scene callback wiring, active-shadow checkpoint restoration,
original fog shading and remaining full-frame services remain open. UI is outside this migration. Apple
hardware validation remains deferred by the user.

The actual player canonical owner/factory is now connected separately; see
[player resource integration](PLAYER_CANONICAL_RESOURCE.md). This does not close
the original/cross-provider frame acceptance gates described above.

Shared conditional/unconditional player/NPC camera phases are connected; see
[shadow frame phases](CHAPTER_SHADOW_PASSES.md).
