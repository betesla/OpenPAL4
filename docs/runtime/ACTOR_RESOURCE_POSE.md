# Canonical actor resource pose adapter

Follow-up: [actual secondary root ownership](SHADOW_SECONDARY_ROOT.md) preserves
complete matrix operands/flags and verifies the real shadow root consumer.

2026-11-09. `ActorResourcePose` connects the existing exclusive root producer to
the constructed 92-word resource prefix owned by the actual game object. It
borrows that prefix and retains the actual main renderer; it neither constructs
a second game manager nor acquires another root producer. Upper code contains
no GL, GLES or Switch graphics calls.

## Shared game policy and initialization order

`GameResourceFrameView` now exposes RebuildClumpFrame, CalculateBoundingBox,
UpdateClumpTransform, UpdateClumpRotation and FinalizeClumpLoad. Owning manager
entry points delegate to the same implementations. Four bodies match the HEAD
owning implementations after qualification/whitespace normalization. The existing
local RebuildClumpFrame implementation has no HEAD body, so it is explicitly
excluded from that source-equality claim.

Initialize after actual main Clump construction and before animation selection,
shadow or light loading. Query real source-Clump bounds once, publish fields
52..71 and execute shared FinalizeClumpLoad. Subsequent position/rotation events
use the original shared policies. Rotation alone deliberately leaves the cached
world sphere unchanged; a later position event refreshes it. Fresh geometry
bounds queries must not replace this cached update path every frame.

The caller serializes mutations between frames and keeps the canonical prefix
alive. Partial mutation failures poison the adapter. Invalid finite inputs and
precondition failures before mutation are rejected without modifying state.
Secondary-root copying requires actual secondary owner services; a nonzero
secondary resource is never silently ignored. Reentry and main-resource
replacement are rejected.

## Public librw scale correction

The independent SDK comparison exposed a real Matrix::scale discrepancy:
65/75 cases had different type flags and 14/75 had different numeric words
(signed zeros lost through generic matrix multiply/add-zero). The public librw
implementation now multiplies the appropriate vectors/components directly and
uses the SDK-observed scale type flags, including unit scale. Scale factors are
copied before mutation to preserve aliased input. No comparison output is
rewritten, rounded, masked or tolerated. See third_party/librw/PAL4_PATCHES.md.

## Evidence

Root: `H:/PAL4/artifacts/librw-original-targets-20261107/actor-resource-pose-20261109/`.

- Public scale: SDL and Android each match all 75 cases / 975 words against
  matching SDK, including flags and signed zeros.
- Original CPK models101/103/106/105, eight operations each: SDL, native EGL and
  Android each match all 32 stages / 1,888 words against matching SDK. Each model
  also passes nine invalid-input/lifetime/reentry/prefix-boundary checks.
- Live original read-only resource/root observation, replaying its exact position
  and yaw174: all38 words match canonical position/rotation/scale plus actual
  modelling and cached LTM. Bounds history is excluded from this comparison.
  The earlier yaw186 comparison remains preserved and rejected for input mismatch.
- Actual N01 NPC enter/leave/motion, retirement retry, hidden restoration and
  image assertions pass after the scale change.
- Existing source-Clump bounds corpus still matches SDK for28 cases /560 words
  after the scale fix. Five pose-comparer tests and six bounds-comparer tests
  pass; flags, signed zeros and different input events cannot bypass the gate.
- Shadow binding enable/update/render/disable/rollback passes SDL/EGL/Android.
  All45 raw same-provider images match their pre-scale-fix captures exactly;
  each comparison includes an unscaled pair and absolute RGB difference image.
  These regression captures are not new original full-frame acceptance gates.
- Four affected sources pass Switch syntax-only and NDK ARM64 syntax checks.
  The library check uses its actual producer flags; an initial diagnostic using
  actor-target flags rejected upstream unused parameters and is retained as a
  command-selection failure, not a production source failure.

## Integration boundary

The default SceneNpcs graphics path now constructs its actual prefix through
the shared view and attaches this adapter before initial position, rotation and
animation selection. Graphics restoration adopts the same unchanged canonical
storage after native checkpoint verification, without replaying game events.
See [NPC canonical resource integration](NPC_CANONICAL_RESOURCE.md).
The default NPC shadow owner is also connected; see
[NPC shadow ownership](NPC_SHADOW_OWNER.md). The default player factory now uses
the same owner; see [player integration and remaining gates](PLAYER_CANONICAL_RESOURCE.md).
Full loader/UVA/secondary ownership and animation-frame bounds updates remain
distinct work; the NPC root connection does not silently claim those capabilities.
Active-shadow checkpoint restoration, original fog shading and remaining full
frame services remain open. Shared shadow phase placement is now connected;
see [frame phases](CHAPTER_SHADOW_PASSES.md). Do not claim chapter acceptance.
Historical Android cross-provider GPU differences remain open. Apple hardware
validation is deferred. No game APK, ELF or NRO was built for these contracts.
