# Portable Combat Reaction

`CombatReactionOwner` owns the portable FendOff reaction around registered
Combat models. The caller supplies a resolver for each model's actual
`ActorPlayback`, plus the live `CombatSkillExecution`, `CombatActorActionEvents`
and an `ICombatActorEventDispatcher`; these borrowed owners must outlive it.
`ChapterCombatStatsActors` implements the production dispatcher. Property
notifications use the Skill execution owner's actual chain, and actor-pair
statistics events use the dispatcher. The roster keeps ownership of the
models and playback.

The original task stores source at `+60` and target at `+64`. Shared
`CombatStatusTasks::FendOff` calls source virtual `+508(target)`;
`NativeCombatActorReactionServices` resolves that same source actor, and
`ActorManagerAttackEvents::FendOffed` dispatches `{source+716, target}` before
forwarding property slot 60 on the source. This source/target/receiver identity
is backed by `H:/PAL4/objs/M12-fend-off-20261019-impact-ida.json` and
`game/ports/windows_rw/package/native_combat_fend_off_impact.md`.

`BeginFendOff(actor, target)` retains both registry identities and selects the
original `z05` motion on task target `+64`, matching the 216-byte message child
created by `FendOffSequenceTask::Start`. The impact child separately calls the
source actor at `+60`; `ProcessFendOffImpact` runs shared
`CombatStatusTasks::FendOff`, which routes through
`ActorManagerAttackEvents::FendOffed` and forwards property slot 60 on the
source. That property notification does not itself change actor state. The
original, separate 64-byte preparation child targets `+48` and calls
`ChangeToPrepareActionTask`; `PrepareAction(target)` consumes that shared task,
sets target facet state 1, emits `ae_state_changed`, and selects original
`z01`. No synthetic `atk` message, HP mutation, or combat-stat mutation is
used to trigger the impact.

The focused contract invokes the shared impact and preparation child caller
boundaries directly. It does not construct or advance the full GOM FendOff
parent or message/effect children. The two registered models are exercised in
both source/target directions so their identities cannot collapse into a
self-to-self fixture.

Event payloads belong to the corresponding typed event owners and remain valid
only during synchronous router callbacks. Call `EndFendOff` after the action has
left its AMF callback, then `Close` before retiring the model registry. Both
participant leases are held until the action is ended.

The focused contract `combat_reaction_owner_tests.cpp` loads registered Monster
2579 (`B01`), Monster 2501 and Player models through the original resource
source. It selects the Player target's real `z05` animation and AMF, consumes
that message timeline, then invokes the shared impact callback boundary. A
second direction selects B01's real `z05` as target when its catalog contains
the action. The checks cover source/target
payloads, source-only preparation, synchronous payload retirement, participant
leases and observer-failure cleanup without inventing an `atk`. Monster 2501's
original model `401` is also loaded as an explicit missing-motion case: its
original clip catalog has no `z05`, so selection returns false and leaves the
current playback untouched while the reaction action retains its participants.
`GameObjectAnimationSwitch::SetCurrentAnimation` returns false for an absent
action before cleaning or replacing the current animation record. The original
`CombatActionTaskOperations::ProcessAction` still returns handled after invoking
actor slot `+0x234`; its animation-complete callback treats a name mismatch as
complete. The focused test verifies missing-motion no-op and lease retirement,
not the absent-motion GOM child sequence itself. It now borrows a real Skill
execution property chain and action events, with an explicit recording event
dispatcher. On 2026-11-11 the revised contract returned exit 0 with the
original game data. The Start/statistics contract also exercised `FendOffed`
through the production `ChapterCombatStatsActors` typed domain and checked
synchronous payload retirement; root reported exit 0. These focused checks do
not execute the full reaction GOM queue. No substitute motion is introduced.

The Wounded factory's `actor+1056` FinalHit condition is the length of the
Monster `EFF_FINAL_HIT` text. `ActorManagerCombatActor::CopyFrom` copies six
text records to `actor+968+16*i`, and the native Monster record catalog lists
`EFF_FINAL_HIT` as the sixth. FinalHit Start also reads that record's text
pointer at `+1052`. A portable factory must use the live Monster record and
retain its actual text, rather than inventing a separate boolean or forcing
the ordinary Wounded branch. Terminal-state gating is the shared
`ActorManagerPropertyState::IsUnavailable` check on actor `+828`.

`CombatDeathStateReset` uses the shared 589970 eight-slot reset and property
state machinery for actors with empty skills, an unwrapped base property and
zero values in those eight states. Validation rejects unsupported cases before
the reset. An attached model additionally requires an alpha-reset callback
backed by the real animation and geometry queue; this binding and the full
death-to-return path remain to be verified. Slot 140 attack-factor queries
read the live actor image through the supported status chain.

`CombatMissActions` owns Miss and QuickMiss parent tasks on the shared
`CombatTaskQueue`, with actual actor leases and System memory. It uses the
shared Miss factory, Start and GOM sequencing; the normal branch dispatches
typed `ae_attack_missed`, forwards the live property chain's slot 64, plays
the target's original `z06` through its actual Player or Monster model action
owner and then runs the real preparation action. The
quick branch retains its original empty Start. Root rebuilt and ran the
original-data queue contract on 2026-11-11 with exit 0, including normal,
quick and observer-failure cleanup cases. The death task domain remains a
separate requirement.

The same domain now also exposes Wounded/QuickWounded with explicitly bound
actor-state, action-event, sound and death-successor services. It reuses the
original Wounded factory and Start, `z07` and preparation children; the death
owner must run the shared successor factory and own any returned task. Root ran the original-data normal/quick Wounded queue
cases with exit 0; their death successor is a controlled recorder, not the
real death domain.

FinalHit can be bound to the real effect group and actor effect owner. Its
shared sequence schedules the original `z01`, optional named Monster effect,
death effect and fade children. Named effect completion compares both handle
words via the shared FinalHit handler; the effect owns a live actor facet lease
until it returns to cache. Stop calls the shared FinalHit completion sequence
through the death domain before the result field is read. These additions have
passed syntax checks only and still require an original-resource fatal run.
The death domain's actor 172 path currently covers the non-revival branch;
the property chain explicitly rejects the unsupported revival-status branch.
Revival handling and the complete natural battle result remain pending.

FendOff and QuickFendOff parent tasks also use the shared factory and GOM
sequencing. The normal task schedules the real impact child, a 216-byte `z05`
message action and the preparation child; the quick task preserves its empty
Start. Motion refresh, task-specific message/effect services and the death
successor are required borrowed services. Root ran controlled original-model
tests for both paths with exit 0; their motion, effects and death services are
test substitutes.
`CombatFendOffServices` supplies the actual message/animation/effect adapter
using the Physical owner's event domain and the same `EffectPlayback`. Its
caller provides the real motion-refresh service and must sync its attachments
before effect playback advances. This adapter has only been syntax checked.
