# Combat statistics actors

`ChapterCombatStatsActors` binds `ChapterCombatGameStats` to the actual
`CombatStartOwner` roster, registry, manager and SkillExecution. It must be
constructed after the Start owner has bound its world and its roster exists;
close it before retiring actors or its borrowed collaborators. The System's
+396 and +416 slots must name those actual owners. Player first-roster
iterators hold actor leases and retain roster order. The two averages use the
Monster and Player first rosters respectively, with the original unsigned
32-bit wrap and division; empty rosters are rejected as in the native adapter.

`DispatchActorEvent` publishes a synchronous typed record containing the
actual registered actor facet and, when required, target identities. Events
whose original callback reads a target reject a missing one. The record is visible
only while its own router domain is dispatching, and its actors are leased
through that call. An untyped or foreign event is rejected; this method must be
called by the real action producer and does not itself perform an action.
Existing action producers have not yet been migrated to this pair domain.

Actor type and Player role index come from the registry and live model. The
indexed stat access uses the live model only when the actual property chain is
the unmodified base terminal; active status modifiers are rejected until the
corresponding virtual queries are implemented. `ICombatStatsMotionFields` is a
mandatory borrowed source for original virtual168 and the +832 turn counter.
No production owner for those fields is presently bound. Consequently this
provider does not establish a complete `combat_start`/`combat_over` path.

The original-data contract passed with the real Start roster, statistics and
SkillSystem owners. It constructs the real Start roster and uses the real
statistics and SkillSystem owners, while a controlled test fixture supplies
virtual168 and +832. It checks event delivery, expired/foreign payloads, live
Player iteration and iterator lifetime. A full native-equivalence or complete
normal-host battle remains unverified.
