# Combat actor action lifecycle

The Player or Monster model's `FacetState` owns the original actor+828 word.
`CombatSystemManagerEvents` validates registered actors but reads and writes
that model field rather than maintaining a second copy. Binding an actor resets
the field to zero as the existing actor-start contract did. `CombatReactionOwner`
can bind `CombatActorActionEvents` so its state notifications use the same
typed event domain and manager consumer.

`CombatActorActionEvents::StartAction` runs shared StartAction and SetState:
touch the constructed SkillSystem for state 2, write the model state, send
`ae_state_changed`, send `ae_start_action`, then forward property slot 28 on
the same property chain owned by `CombatSkillExecution`. Both event tokens are
valid only inside synchronous callbacks; the owner resolves the actor and the
actor+716 facet identity while it holds a registry lease. The manager binds to
this owner and resolves typed state events before its own callback. Destroy the
action event owner before the manager and SkillExecution owners.

`EndAction` uses the same shared lifecycle: when the facet state is 2 it
sets state 1, emits its state event and calls the supplied real motion refresh;
then it emits `ae_end_action` and forwards property slot 32. The caller must
provide motion refresh when that state is active. The focused original-data
actor-start test contains assertions for this ordering, typed identity and record
retirement; the latest EndAction assertion has not yet been run. Production
composition and complete reaction behavior remain pending.

The model also owns actor+832 as `TurnCount`; manager reads and writes the same
field and actor binding initializes it to zero. Original 52B8D0 increments this
word through facet+116 during `CanTakeAction`; PhysicalAttack finish instead
calls the skill-batch trigger14 and must not increment it. The actual 52B8D0
runtime and original effect-cleanup reset still need to be connected.

`CombatActionEndOwner::BindDeath` subscribes the original mode-3 death handler
and calls the shared `CombatEventProcessor` with the same owner and +136 latch
as `ae_end_action`. It requires the real death event records and actor exit,
replacement, revive-status and global monster-progress services. The adapter
was exercised with original M01 resources and the actual death services: a
natural battle reached victory after 1,621 frames, with three commands, one
Stunt, two deaths and RNG index 73 (`full-battle-death-native-root-20261112.log`).
This does not establish rewards, result presentation or the return to the maze.
