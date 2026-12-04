# Combat normal attack effects

`CombatNormalAttackEffects` invokes the shared `NormalAttackTask::HandleActor`
and `NormalAttackEffects` against the registered live models, the same
SkillSystem RNG and original formula catalog. Actor arguments at the task
boundary are logical `0x80000000 + id * 0x1000` addresses; reaction tasks
receive registry IDs. The initiating task and participants remain borrowed,
and actor leases prevent retirement during synchronous handling.

Physical and critical notifications use the shared actor event ordering and
property slots 52/56. The received-attack property slot 36, immunity event,
live HP/rage updates, reflected-damage gate, four skill triggers and
Wounded/Miss/FendOff registration retain their original order. The reaction
owner must register real tasks on the initiating queue.

`CombatNormalAttackActorServices` uses the live manager state and property
queries for readiness and modes. Monster slot 428 uses the constructor-copied
`MA_ATK_ADDED_RAGE`; Player slot 428 returns the original constant zero.
Slot 432 reads stat 1 through the property chain, including the verified
EAST_B1/B2/B3/B4 wrappers; other status virtuals remain explicit gaps.
`CombatPrimaryStateTransition` implements the normal-hit slot 148 reset to
zero through the shared state setter, the synchronous typed state event and
the shared property-chain removal. It rejects a timed skill whose record has
field60=40 before mutation: the original conditional cleanup leaves a
tombstone, emits `ae_remove_mutex_skill`, and can invoke slot 276; those
owners are not yet implemented. Other slot 148 values are outside this owner.
Attack range is read from the original copied role/monster field.

`combat_normal_attack_effects_tests.cpp` supplies an original-data fixture
helper covering an item/fend-off branch and a physical hit with the shared
RNG, live HP, physical event and Wounded registration. The original-data
Host `combat_actor_start` contract passed with this helper and the primary
state helper. Its reaction and motion services are controlled fixtures; it
does not establish a complete battle. A complete
battle, reaction playback, other status-modified indexed values, and timed
skill conditional cleanup remain open until their providers are assembled and
tested. `combat_primary_state_transition_tests.cpp` adds a real-owner fixture
helper for B4 reset and its typed event, also passed in that Host contract.
