# Combat SystemManager event domain

`CombatSystemManagerEvents` owns the action facets and the ordered stage/alive
event consumer. Construct it before `CombatStageEntry`, then bind the empty
stage before creating actors. This order makes the stage insertion callback run
before the manager checks stage readiness. `CombatSchedulingStartServices`
binds each facet before forwarding actor preparation.

The scheduling context must expose the same Combat state owner used by
`CombatMonsterStateEvents`, together with the real SkillSystem and global
system access. The Monster state event owner checks that identity before it
claims the typed event domain or subscribes to the router.
Monster alive handling uses the shared actor state event sequence and the base
property forwarding chain; non-base chains and owned skills are not supported.

Leave the stage and retire each facet before clearing its roster, and close the
manager while its bound stage still exists. This domain does not implement
frame dispatch, action rates, turn execution, or all SystemManager events.

`AoEReadWord`, `AoESetProgress`, and `AoEInvokeManagerSlot4` expose only the
bounded logical manager/list and action-progress operations needed by the
shared initial-progress distribution callback. The companion
`CombatSystemManagerAoERuntime` supplies the original formula, RNG, registry
group, and scoped StartType mapping; it does not add a second scheduler.

Wave17 integrated original-data ActorStart contracts pass on Linux and Android
x86_64. They exercise the actual registry/roster/stage/world plus these owners,
including readiness resume, duplicate-alive progress reset and canonical-state
mismatch rejection before subscriptions. Skill/global systems and downstream
full initialization are controlled test services, not a playable battle claim.
Commands/hashes: H:/PAL4/artifacts/android-mainline-wave17/final-results.json.
