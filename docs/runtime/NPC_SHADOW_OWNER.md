# Default NPC resource and shadow ownership

2026-11-09. The default ChapterSceneRenderer NPC factory now creates actual
shadow owners from original CPK resources. SceneNpcs entry/leave callbacks and
resource updates consume those owners. This connects a real game collection to
the previously verified mask/light/root adapters; UI is unchanged.

## Source assets and lifetime

Arena loading retains each NPC's original shadow DFF, decoded through the
existing ArenaSource reader with the actual main hierarchy. Shadows retain
their independent original textures and geometry flags. One shared original
Common/rpHookNameTable.hnt owner is loaded per ArenaSource; repeated requests
neither append duplicate records nor lose the names while masks retain them.
There are no extracted files or Python-generated runtime caches.

Actual source bounds and FinalizeClumpLoad initialize the main canonical prefix
before the shadow/light is created. Original position/rotation events then copy
the complete main LTM into that real shadow root. Default animation selection
precedes the original scene-entry camera enable call. Scene leave disables only
camera/rasters; Clump/light persist until their creating owner is destroyed.

The factory verifies both original UVA-file absence and decoded material slot
absence before using the empty-schema path. Present UVA is explicitly rejected
until its actual actor material/schema owner is connected. An unknown resource
is never silently treated as an absent dictionary.

## Actual body visibility and update order

DrawPreparedNpc now calls unchanged shared GameResourceFrameView::RenderClump,
original667510, with the current real camera's sphere classifier and the actual
actor submission callback. This updates canonical word7 from cached world sphere
words56..59. It preserves unloaded/mode0/outside behavior and prevents duplicate
submission/reentry. Position/rotation mutation during its body draw is rejected.

SceneNpcs::Advance calls the actual shared resource update before advancing
ActorPlayback. The resource policy therefore consumes the prior body visibility
and prior already-produced HAnim pose. It does not sample another animation
clock or replace cached bounds with a fresh geometry query. The separate original
ActorInstance bounding-box update remains unconnected; this is not a claim that
every ActorInstance Update service is complete.

The original667510 body was read again from active IDA and all119 bytes matched
the canonical PAL4.exe (SHA256
9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3).
Its loaded/mode/sphere/render/word7 branches agree with the reused shared policy.
The adapter adds actual services, not another implementation of those branches.

## Verification

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/npc-shadow-owner-20261109/`.

- Original N01 and Q01 NPCs have no corresponding shadow DFF. The default factory
  preserves that real absence. These tests are not populated-shadow acceptance.
- A read-only C++ inventory found genuine shadow-bearing NPC records. Original
  Q03/XN03, MN001/model101, exercises the unmodified original scene/NPC/model data
  through the default factory on SDL and Android. Its CPK bytes match on both
  hosts. Visibility/camera inputs are controlled diagnostics, not story replay.
- Original entry/leave/reentry callbacks enable and release actual camera/rasters
  while preserving the real light. Owner destruction returns all owned lights.
- An outside body pass clears word7; its next resource update preserves the mask.
  After admission, the resource-generated mask exactly matches an independent
  invocation using the actual pose from before the next animation advance.
- The actual owner projects84 vertices onto the original BSP and changes world
  pixels on both providers. Saved comparisons include unscaled800x600 pairs
  (1600x600) and absolute RGB difference images. Projection on/off must differ;
  independent-prior-pose/resource masks must match exactly. New world captures
  use the production top-down active-frame capture API, before presentation.
- Cross-provider observations preserve identical camera operands, complete
  prior pose matrices and canonical resource words. Exact pixel equality is
  still unverified: the current32x32 mask differs at86 RGB pixels (max delta10),
  and the projected800x600 frame differs at206449 RGB pixels. SDL reports native
  DXT support; Android SwiftShader does not. That capability difference is a
  diagnostic lead, not proof of the sole cause. These failures remain visible
  with unscaled pairs and difference images; no tolerance or mask is applied.
- Ordinary N01/Q01 actor checkpoint tests explicitly omit shadow resources using
  a named diagnostic policy. Their original actor/task/Frame/92-word restoration
  checks remain active. This policy is not used by the production factory.

## Remaining work and enforced boundary

SceneNpcs::RenderShadow exposes the actual per-object projection consumer.
The chapter now uses shared GameWorldFrameProcessor pre/post camera regions,
actual CPK fog metadata and the distinct scene-state-clear/GPU-presentation
boundaries. See [shadow frame phases](CHAPTER_SHADOW_PASSES.md). Original fog
shading and the remaining complete-frame services are still unconnected;
camera-phase validation does not establish original whole-frame equivalence.

Active shadow checkpoint/recreation is also still open. Both object retirement
and the complete global Frame checkpoint reject these uncoordinated owners;
rejection does not partially freeze gameplay. Actor-only restoration must not
claim to restore a light, camera, mask or its filtering history.

Full player scene callback wiring, actor UVA material/schema updates and the
remaining original/cross-provider image gates remain open. Apple hardware tests
are deferred. Standalone diagnostics and Switch/ARM64 syntax checks do not imply
a completed game APK/NRO or hardware acceptance.

The actual default player canonical resource owner is now connected; see
[player resource integration](PLAYER_CANONICAL_RESOURCE.md).
