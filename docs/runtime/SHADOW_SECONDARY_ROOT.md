# Actual secondary root ownership

2026-11-09. ActorResourcePose now passes the complete numeric source LTM,
including its type flags, to the actual secondary root producer. The earlier
Matrix-only callback discarded flags. `MakeActorSecondaryRootServices` retains
the real renderer and its single exclusive root event lease. Transform and
update_objects remain separate public Frame operations; there is no private
RenderWare matrix algorithm or extra animation clock.

`ActorRootEvent::transform` carries the twelve binary32 component words and
flags. The librw backend restores this numeric operand and calls the existing
public Frame::transform operation. BorrowRootFrameState observes actual source
modelling/cached LTM and Frame flags without getLTM or synchronization. Its
leased wrapper requires the current idle device. No native graphics API enters
the public interface.

## Actual mask/light consumer

ActorShadowMask and ActorShadowBinding can lend their actual shadow root services
once. In this mode the mask update borrows main skin frames and reads its own
already-produced root/light. It no longer overwrites that root from a draw-time
main matrix. Legacy standalone diagnostic masks retain the explicit root path;
using that override after a resource-root binding is rejected.

Root service closures retain the real mask owner and actual root producer, so
neither the borrowed Clump nor its light can disappear during a caller's pose
update. Callers release these leases with their pose owner. Camera/rasters still
follow the existing independent enable/disable lifetime. Root mutation is
rejected during mask work or after mask failure, and duplicate producers fail.

Borrowed-shadow skin upload may coexist with its separate root producer.
Independent actors still reject SetFrames while their original event producer
is bound. The borrowed update only supplies skin matrices; tests verify that
actual root modelling, cached LTM and flags do not change.

## Verification

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-secondary-root-20261109/`.

- Four original main/shadow DFF pairs101/103/106/105, eight shared resource
  operations each. Matching SDK, SDL and Android export actual canonical fields,
  main root and secondary modelling/cached LTM. Both portable providers match
  all32 stages /2720 words each, including matrix flags and signed zeros.
- The comparator requires byte-identical main DFF, shadow DFF and input events.
  Additional tests reject changed shadow assets, flags, signed zeros, different
  input events and truncated records; existing bounds/pose gates remain active.
- Real CPK/BSP binding tests now drive the mask Clump through those root
  services. Enable/re-enable/update/disable, projection, rollback, duplicate
  producer rejection and resource cleanup pass on SDL and Android.
- All30 same-provider mask, surface and projected-world regression images remain
  byte-identical to the preceding tested path. Each includes an unscaled pair
  and absolute RGB difference. These are regression gates, not new original
  whole-frame or cross-provider acceptance.
- Read-only observation, independent actor override rejection and borrowed skin
  update preserving root state are checked separately on both providers.

The first SDK diagnostic omitted ApplyDialogTransform in its adapter and therefore
left the secondary root unchanged. That invalid-oracle result is preserved in
first-comparison.json; the fixture now invokes public RwFrameTransform. A later
mask failure exposed the overbroad frame-upload/root-consumer guard and was fixed
only for borrowed shadows. An ownership negative test initially caught the wrong
exception type; its exact-message/state-preservation check now matches the
backend's existing rejection. None of these failures was handled by changing
output values or excluding comparison words.

## Remaining integration

The actual mask/light root producer is now used by the default NPC creating
owner; see [NPC shadow ownership](NPC_SHADOW_OWNER.md). The actual player owner
and both original player/NPC camera-phase positions are connected separately;
see [player owner](PLAYER_CANONICAL_RESOURCE.md) and
[camera phases](CHAPTER_SHADOW_PASSES.md). Canonical UVA/frame work, original
fog shading/full-frame services and active-shadow checkpoint recreation remain open.
Their checkpoint guards remain in force. UI is outside this migration; Apple
hardware checks remain deferred. Only standalone diagnostics and syntax checks
are used here; no game APK/ELF/NRO is produced.
