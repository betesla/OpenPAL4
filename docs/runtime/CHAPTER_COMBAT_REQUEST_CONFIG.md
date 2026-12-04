# Combat request configuration

`ChapterCombatRequestConfig` reads the state-owned XML in
`ChapterCombatRuntime` for the three CombatSystemStart configuration queries.
Its monster operation runs the existing `CombatMonsterCreation::Create` logic
and passes each resulting ID, position and abnormal state to the supplied real
actor factory. Duplicate occupied positions are deferred to position 6 by the
shared algorithm. The source is designed for the handoff's element-only,
integer-attribute documents; general original binary XML conversion is not
claimed. The actual actor factory and the other Start services remain required.
