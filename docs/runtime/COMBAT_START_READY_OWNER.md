# Portable Combat Start Ready Owner

`CombatStartReadyOwner` wraps an existing `ICombatSystemStartServices` platform
owner and replaces only its `CommitReady` operation. Construct the wrapper,
pass it as the platform to `CombatStartOwner`, then call `BindStartOwner` before
dispatching Start. All other Start operations continue to delegate to the
original platform owner.

The ready commit reuses `CombatSystemStartReady::Commit` and reads the actual
`CombatStartOwner` roster, registry, stage, and `CombatSystemManagerEvents`.
Each ready Player must be registered as a Player, present in PlayerStage, and
bound to the actual manager event owner. Successful commit installs the
required input callback, writes `CombatSystemFrameState::phase = 1`, synchronously
dispatches `combat_prepare`, and resets a selected spatial listener to the
origin in that order. Exceptions preserve the shared algorithm's partial
commit behavior. A failure before the prepare consumer changes phase leaves
phase 1; the inactive prepare branch may publish phase 2 before a later
`combat_start` callback or listener reset fails.

The constructor requires three live platform owners:

- `ICombatStartInputCallback` must install and report the actual input callback.
- `CombatPrepareEventOwner` is the registered mode-1 `combat_prepare`
  consumer. It owns logical payload tokens and calls the shared
  `ActorManagerCombatPrepare` algorithm. It may not encode a host pointer in
  the router payload.
- `ICombatStartSpatialListener` must update the selected spatial audio
  listener. In-memory camera-follow vectors are not a listener implementation.

At readiness, the adapter checks that the payload owner uses the same
`NativeScriptEventRouter` and that its actual mode-1 subscription is live. The
mode-3 target-selection subscriber can still receive the same synchronous
event through normal router dispatch. The native Start sends an address of its
stack `start_type`; this portable boundary uses a logical payload token owned by
`CombatPrepareEventOwner`. On the inactive branch, the shared original handler
publishes phase 2 and synchronously dispatches `combat_start`. The active
branch requires actual effect, text and random services before it can run.

No ChapterHost/NewGame composition currently binds these three dependencies.
Creating this owner alone is not evidence of a successful full Combat Start.

The request field initialization at 5756D0 writes phase 7 before roster
creation. The portable Ready provider checks phase 7 at the commit gate and
during input installation; the shared Ready tail then publishes phase 1.
Phase 0 belongs to the pre-request/waiting path.

`combat_prepare_event_owner_contract_tests.cpp` covers the inactive transition
with actual mode-1 router subscriptions and unavailable effect services,
showing that this branch reaches phase 2 without synthetic effect success. It
does not verify the active effect path or app integration.
