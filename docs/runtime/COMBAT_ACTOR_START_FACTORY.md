# Combat actor start factory

`CombatActorStartFactory` creates the session's `CombatSkillExecution`,
`CombatMonsterAliveEvents` and `CombatMonsterStateEvents` against the actual
Start registry, manager, router and scheduling context. Monster stats bind
before the skill property chain; Player stats are supplied by the existing
roster binding. Actor retirement first clears every registered skill collection
and its cross-actor contexts, then retires each property and stat lease before
the registry removes the model. Failed partial preparation is tracked per actor.

Entry calls the shared `ActorManagerEffectSetup::Initialize` (52CFD0); its
canonical +828 and +832 fields map to the existing manager/model state, and
slot 24 writes the model's original mirrored +332/+668 slot fields. The
existing stage owner executes the original join. `CombatActorStartMotion`
binds logical actor and child addresses to the real models, stage lists,
property queries, playback and transforms. It runs the shared Monster and
Player motion algorithms and owns their pending bytes. The native comparison
is `native/renderware/combat_actor_entry_native.cpp`,
`combat_actor_model_owner_native.cpp`, and `combat_player_motion_native.cpp`.
The portable normalization and acos have not been compared with the SDK/CRT
for bit-exact results.

Player alive uses the shared `ActorManagerStateEvents::BecomeAlive`, the same
manager and scheduling state, and the actual registered Player. Its property
forwarding is currently limited to the verified terminal base property; it
rejects live skills or a non-base property chain. Events use the same untyped
actor identity convention as the existing Monster alive owner. Typed actor-event
composition and non-base property forwarding remain unverified.

At 575D0E, Start calls virtual +20 on the live Scene Player script object at
Player+0x654. IDA shows its 8430E8 vtable entry points to 4404C0, the existing
`GameObjectPropertyAccess::Get167`; the return value is discarded. The factory
uses `CombatPlayerSourcePriority` to read that field from the borrowed
`PlayerRoster`/`ScenePlayerCombatSource` before making the Combat copy. This
does not clear or rewrite the Scene Player's data.

The host must supply an effect runtime that resolves the supplied logical actor image, its child,
the +892 byte, and the three real attachment handles. In particular, the
portable effect attachment's T1 actor facet and typed attach event are not yet
available; none of these methods may report successful work without those
owners. Monster passive skill processing, Player equipment skill processing,
and non-base Monster alive properties remain explicitly unsupported by the
existing model/alive owners. Scene departure, task queue and Combat game-object
retirement remain separate prerequisites of the existing Start owner. This
factory does not make the normal Combat route ready or playable by itself.

The implementation has passed syntax checking only. The production fixture can
call `VerifyCombatActorStartFactoryActive` and
`VerifyCombatActorStartFactoryRetired` from
`tests/combat_actor_start_factory_test_support.cpp` to check original-data
actor preparation, mirrored slots, live owners and session retirement. These
checks still need to run with real M01 actors and effect/motion consumers; the normal
save-to-encounter route must be tested after application composition.
