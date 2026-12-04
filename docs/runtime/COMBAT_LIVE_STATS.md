# Portable combat live stats

`CombatLiveStats` owns a copied `PlayerPropertyState` and implements the
current-stat write path using `PlayerPropertyValidator` and `CombatHealthState`.
The caller supplies synchronous event callbacks and the index 4 actor mirror.
Health state precedes the attribute event; the attribute event receives the
requested value. Addition wraps at 32 bits before validation. Callback failures
propagate after preceding mutations, as in the native path.

`CombatMonsterModel::BindStats` converts its copied original Monster record
through the shared BASIC schema and owns the resulting stats. The callback
target must outlive the model. Initial health state is zero, matching
the constructed actor; the caller must run the appropriate initialization path.
Original `0x5334A0` constructs via `0x5308C0` and copies the Monster record
through `0x531170`. M01 records 2500/2501 have copied current HP 0 and maximum
HP 70/30. Entry `0x52CFD0` runs cleanup and stat rebuild, then slot 572
(`0x531720`) restores HP from stat 0 and MP from stat 2, refreshes the model,
and emits `me_join_stage` then `me_join_scene`. `JoinStageAndScene` reuses that
shared algorithm with borrowed model/event services. The model now requires
cleanup and shared value rebuild before join, and rejects nonempty skill
execution. Its value owner covers 61 of the original 84 words; real skill
execution and production routing remain unbound. It is not a complete actor
entry or skill implementation.
Ownership classifier reports `OWNERSHIP_REVIEW_REQUIRED` for `0x531720`;
the game vtable and native join review establish its game-side role.
This component does not create a registered actor, execute skills, route
production events, handle death tasks, or provide a battle roster.
Those consumers must be connected before it can support production combat.

The first production dependency in `0x52CFD0` for the supported empty-passive
M01 Monster path is the actor health/state event owner. After slot 24 and skill
cleanup, slot 276 runs `0x531450`; original records 2500/2501 start with HP 0,
so that rebuild changes health state from 0 to 3 before slot 572 joins stage.
`CombatMonsterStateEvents` now binds the actual Monster's `CombatLiveStats` and
owns typed synchronous `me_state_changed` records containing the logical actor,
state index and previous value. Its mode-3 consumer runs the shared `0x57B570`
handler against the caller's canonical `ICombatSystemState`: a matching target
Monster in state 3 sets that same CombatSystem state to 6. `CombatMonsterStatStartServices`
binds this producer during actual actor creation. The event router admits one
typed payload owner and scopes dispatch provenance, so foreign or nested events
cannot reinterpret a coincident token as its record. The actor is leased through
dispatch and record access ends when dispatch returns. Retire each receiver before
unregistering the actor, while keeping the event owner alive until models die.

The original `me_state_changed` consumer is `0x57B570`, not SystemManager. A later
transition out of state 3 invokes the real alive path, including
`ae_state_changed` and `ae_become_alive`, which must reach the ordered
SystemManager/stage subscribers. That alive/property chain and level mirror are
mandatory external `ICombatMonsterStateServices`; the portable SystemManager is
not yet connected. A no-op receiver or a later readiness refresh would change
ordering. The x86 native health adapter cannot be reused directly: it owns native
32-bit actor/property addresses and synchronous record storage.

After this event boundary, full entry still needs the original slot-396 motion
and effect owners. The portable Combat model view currently exposes position but
not the original child rotation operation; its original SDK normalization and
legacy acos dependencies must be supplied rather than approximated. This is a
separate later gap, not a reason to bypass the earlier event transition.
The focused test exercises exact HP death/revival event payloads and order,
clamping, invalid indices, wrapping, callback failure, construction and the
index 4 mirror. Checks remain active with `NDEBUG`. The shared extended setter
returns a fresh current-stat query after validation; invalid indices return the
index. It does not establish complete combat parity.
The focused test passed with host g++ and Android x86_64 NDK at `-O2 -DNDEBUG`.
The M01 original-resource join test passed on the host and Android emulator
with the original gamedata package, using explicit test model/event callbacks.
