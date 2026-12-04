# Combat death task domain

`CombatDeadTaskDomain` binds to the same `CombatTaskQueue` and System
`ObjectMemory` as reaction tasks. The QuickWounded and QuickFendOff successor
paths call their shared original factories and retain both actor registry
leases. The shared QuickDead start constructs the event 43 and Dead children;
the shared GOM container controls their wait, execution and retirement. Event
43 uses the SkillSystem descriptor and the live `EAST_E` setter.

The final child requires `ICombatDeathLifecycle::BecomeDead`, which must execute
the actual actor 544 lifecycle. `CombatActorDeathLifecycle` implements bounded
Player and empty-skill Monster paths through shared
`ActorManagerStateEvents::BecomeDead`, the shared reset helper, actual skill
cleanup and stat rebuild, facet state 4, typed `ae_become_dead`, and property
slot 88. Player death now uses the same skill cleanup and Player stat rebuild
owners. Monster skill collections and Player skill-bearing equipment remain
unsupported and are checked before mutation. The Player original-resource
fixture is not yet connected to an executable. The reset helper
requires the actual model-alpha/geometry-queue service for an attached model;
that production binding and the original-data lifecycle test remain pending.
Active Dead now constructs the shared collapse, EFF6 and
FadeOff children, requiring the actual Combat effect group. This path has only
passed syntax checks; effect placement, fade timing and full actor lifecycle
still require an original-data run. The queue must be drained before the domain
or borrowed services are destroyed.

`TestCombatQuickDead` is a controlled original-model fixture with an observing
lifecycle service, verifies shared QuickWounded factory, GOM and retirement.
The host `pal4_combat_actor_start_contract` linked and passed with original
game data. `TestCombatActiveDead` adds an original-resource active-path fixture,
but has not yet been linked or run. Neither fixture verifies the real actor 544
lifecycle or first-battle completion.
