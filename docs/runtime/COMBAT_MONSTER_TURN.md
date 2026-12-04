# Portable Monster turn boundary

The original Monster facet runs `ActorManagerFacetActionEvents::CanTakeAction`,
including the pending-event check, before emitting `me_can_take_action`.
`CombatMonsterTurnState` supplies the shared turn-state algorithm with the
Monster model, property chain, skill batch and scene model alpha owner. Like
the current Player state adapter, it rejects nonempty dynamic skill/status and
death branches until those owners are connected. The Monster model holds the
turn values and pending word; writers and the pending-event processor still
need to use that same storage.

`CombatJointEventOwner::EmitMonsterCanTakeAction` dispatches a typed actor
record with a synchronous registry lease. `CombatMonsterReadyOwner` subscribes
at mode 2 and calls shared 57C370 and 52B410 with the live System, stage and
property chain. `CombatAiActions` provides the normal attack branch using the
shared probability, candidate pool and target weighting routines, the actual
SkillSystem RNG and attack queue. All eight original probability slots use
their shared direct or skill pipeline algorithms. The skill pipelines inspect
the Monster's five actual skill IDs, types, costs and command availability;
normal attack is reached only where the original algorithm falls back. Magic
and Stunt choices use the shared target selection and weighting before rejecting
at their unbound action factories. Flee rejects at its unbound action factory.

The original database loader retains `AiConfig` and `AiProperty` tables.
`CombatAiCatalog` builds the original 14- and 17-word numeric records in table
order, replacing duplicate keys in place and validating property weights with
the shared `GameDataValueRecord` algorithm. `CombatAiDecisionOwner` connects
the shared decision and classification algorithms to the live property chain,
actor stats and stage. The AI owners require actual logging callbacks. Original
resource execution, non-normal action domains and pending events remain to be
validated or bound.
