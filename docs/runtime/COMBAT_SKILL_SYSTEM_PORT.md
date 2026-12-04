# Combat SkillSystem Owner

`CombatSkillSystemOwner` is the portable owner for the shared SkillSystem
construction and data lookup algorithms. It builds logical 132-byte Skill
records from `OriginalCombatData`, including the original property schema and
parameter text layout, then resolves them through `SkillDataLookup`. The record
and event images live in `ObjectMemory`; no host pointer is narrowed to a game
address.

Construction calls the shared `SkillSystemLifecycle`, `SingletonManager`, `SkillSystemEventRegistry`,
`ScriptSkillVector8`, and `SkillSystemDispatch` implementations. It owns the
2360-byte SkillSystem image, 77 Combat property event records, the sorted
39-callback vector, the `CombatNSkill.log` stream, and a borrowed shared game
`RandomNumberGenerator`. Original property callback addresses are retained as
lookup identities only. The event records use the existing Player BASIC and
script-binding schemas; their typed actor read/write receiver is not part of
this owner.

`CombatSystemColdRuntimeAdapter` can bind this owner for its real `GetSkillSystem`
operation. The shared singleton manager registers factory `0x58a050` and cleanup
`0x58a0b0`; repeated cold lookups return the registered instance, and owner
retirement runs the registered cleanup before releasing the registry. When no
owner is bound, the adapter continues to delegate `GetSkillSystem` to its
platform runtime. This binding supplies only the SkillSystem lifecycle and does
not declare Combat state 3 ready. Skill callback execution still needs a
portable actor property receiver and concrete callback services; unsupported
dispatch throws. Start, Combat UI, frame/update, outcomes, and Scene return
remain separate provider gaps.

The contract test checks the shared singleton lifecycle and cold `GetSkillSystem`
binding, original sorted Skill lookup,
callback token vector, 77-entry property table and its index-78 sentinel, shared
RNG seeding, logger output, destruction, and reconstruction. With an original
game-data path it also loads `combatDb.db` and the original database CPK, checks
the 229-row translation catalog and real Skill ID 7679, then constructs the
same owner from the original Skill table. This is subsystem ownership evidence,
not an entered or playable battle.

`ProcessSkillById` resolves a database ID for a top-level request. When a shared
caller already has a resolved Skill record, `ProcessSkillRecord` dispatches that
record directly: `SkillSystemDispatch` reads the callback `FUNCTION` at record
offset 16, which must not be mistaken for another database ID.
