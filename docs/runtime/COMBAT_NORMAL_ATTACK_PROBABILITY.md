# Normal attack probability

`CombatNormalAttackProbability` maps registered Combat actor identities to
their live current-property words, and calls the shared original
`CombatProbabilityCalculator` for `CheckHit`, `CheckFloatProperty`, and
`CheckDodge`. It borrows the original formula catalog and obtains the RNG
directly from the supplied SkillSystem. Both actors are
leased during each synchronous call. Invalid identities and an unconstructed
SkillSystem fail before a random draw.

`Calculate` and `CalculateExtended` also reuse the shared
`CombatNormalDamageCalculator` and `ActorDamageAccessors` with live actor
current-property words. They return a damage pair only; they do not write HP
or register a reaction. The test helper checks deterministic output and the
original six and five random draws for these respective paths.

The independent original-data fixture helper in
`tests/combat_normal_attack_probability_tests.cpp` compares real actor values
and formula factors against a separately advanced RNG, exercises both dodge
bounds, verifies draw counts and rejects an invalid actor. It restores the RNG.
It requires integration into an original-data test executable and has only been
syntax checked; it has not yet been run.

`CombatPropertyChainOwner::AllowsNormalAttack` and `AllowsDamage` expose the
original slot 8 and 12 gates using the actual owned chain and actor identity.
They are not yet connected to an effects provider.

This is not a normal-attack effects provider. The remaining composition needs
the actor 424 reflection gate, attack/received
notifications, scaled metric transfer, actor 260 state events, and queued
Wounded, Miss and FendOff task domains. The attack AMF child must call the
shared `NormalAttackTask::HandleActor` with these real services. No fallback
damage, actor flags or reaction task is supplied here.

Actor 260 is `ScriptSkillCollection::ProcessSkillsBatch`, not the typed
statistics event dispatcher. `CombatSkillExecution` already contains the
skill context callback machinery, but its live permanent and timed collections
are not yet adapted to that batch algorithm. In particular, callback-driven
collection mutation and source-actor leases require correct handling.
