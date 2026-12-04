# Combat Stunt effect

`CombatStuntEffect` maps an original Stunt record to the shared `StuntTask`
and retains the source and target actor identities. `Prepare` performs the
original stunt notification and Rage, money and item costs. `Impact` and
`ImpactTarget` run the original target eligibility, hit notification, Skill
trigger and state callbacks. Callers must supply the live actor, inventory,
formula, stage and Skill trigger services; the owner never invents these.

The original M01 2501 record offers Stunt 15001: `ACTTYPE=0`, `TARGET=2`,
`CONSUMED_RAGE=10`, `ATTACHED_SKILL=17057`, animation `X01`, target effect
`H_401_X01_1` and binding `hook_ef_pos`. Its AMF attack message starts the
target effect; the actual effect callback, not the source animation message,
must call the impact owner. An animation finish is not GOM completion.
The original `H_401_X01_1` document contains a `MessageTask` named `ATK`
with wait mode 2 and wait time 0.2, as well as a `StopEffectTask` with wait
mode 1 and wait time approximately 0.7. These values describe the original
effect tasks; they are not a replacement for executing the effect scheduler.

The original-data Stunt effect test covers record extraction and callback
order with controlled services. `CombatStuntActions` now owns the shared
Stunt parent, Face and StuntAction children and their queue lifecycle. The
original-battle driver binds it to the live AI and shared Combat owners.
The domain currently accepts Monster sources with `TARGET=2`, `ACTTYPE=0`,
and no item or money cost. Natural AI selection and the complete original
battle path still require runtime validation. Only Stunt 15001 is accepted;
other Stunts are rejected until their behavior is bound. The diagnostic
`combat_stunt_effect_plan_probe.cpp` inspects the original effect document.

`CombatStuntActionChild` owns the live subscriptions and effect adapters;
`CombatStuntEffectEvents` routes only its registered handles through the
existing Combat effect message owner and the shared StuntAction callbacks.
`CombatStuntRecordImage` retains the complete original Stunt schema and text
storage. `StartAction` runs the shared StuntAction start, including its
SetTarget cost path; callers must not also call the diagnostic `Prepare` path.

`CombatStuntActorEvents` routes the original `ae_stunt` event and property
slot 72, and the target's received-Stunt property slot 44. The event uses the
existing Combat stats typed payload domain and carries the original record
token as its third word. The child binds that event to the retained original
record, the live actor services and the attached Skill trigger.
