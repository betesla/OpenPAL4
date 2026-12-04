# Portable Combat Stunt impact

`CombatStuntImpactConsumer` is a bounded diagnostic for Stunt business impact.
It retains source and target identities from
`CombatActorRegistry`, binds the source `ActorPlayback` AMF callback, and sends
the original `atk` message through shared `StuntTask::HandleActorInternal` or
`StuntTask::HandleActor`. The shared algorithm applies the target hit before
`CombatSkillExecution::ProcessSkill` runs the record's attached Skill chain.
The consumer reports animation completion separately from GOM/action
completion. Callers may retire its AMF binding after `ActorPlayback` has
finished and `Advance` returns; this does not satisfy the shared Stunt task's
completion gate.

Target eligibility, readiness, hit/state notifications, group damage scaling,
and group target order are required services. Group order comes from the live
Combat stage owner; the consumer rejects duplicate or unregistered actor IDs
instead of constructing candidates from registry allocation order.

This does not yet own Stunt cost/effect setup, GOM effect creation or effect
completion events, animation selection by the combat sequence owner, full
combat action scheduling, or production CombatState registration. The class is
not wired to the normal Switch battle path, so it does not close the current
M01 state-owner failure. It is a bounded callback seam for the `atk` impact and
attached Skill execution only.

The original M01 model-backed probe observed `401/X01.amf`: one uppercase
`ATK` at 1.68965495 s, then animation completion at 2.66666675 s. No `endact`
message was present. Subsequent original effect inspection established that
this source animation message creates `H_401_X01_1`; the target effect's own
`ATK` message triggers the actual impact. Consequently this diagnostic applies
impact too early for Stunt 15001 and must not be wired into live battle. It also
uses the narrower `ProcessSkill` path, while the action owner uses the shared
`TriggerSkillForTarget` chain. Animation finish only permits retiring this
observer and does not satisfy `StuntActionTask::CheckStatus`.
