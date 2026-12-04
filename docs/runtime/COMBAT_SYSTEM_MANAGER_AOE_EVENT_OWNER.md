# Combat SystemManager AoE Event Owner

`CombatSystemManagerAoEEventOwner` owns the two mode-3 SystemManager callbacks
used by the first normal Combat start phase. It reuses the shared
`SystemManagerAoE::Distribute` and `SystemManagerAoE::InvokeManager` algorithms;
it does not create actors, initialize the roster, or mark the battle ready.

## Original routing

`ActorManagerMainEventHandlers::Bindings` registers mode-1
`combat_prepare` at `0x53cf20` and `combat_start` at `0x57b8d0`. The latter is
the IDA-verified empty `CombatStateReset::NullSub3` callback. It is not the
work that advances the normal start phase.

`SystemManagerHandlers::Bindings` separately registers mode-3
`combat_prepare` at `0x5280d0`, which runs shared `SystemManagerAoE::Distribute`,
and mode-3 `combat_start` at `0x5283d0`, which runs
`SystemManagerAoE::InvokeManager` and reaches manager virtual slot `+4`.
`NativeCombatSystemManager` uses these same shared handlers and maps virtual
slot `+4` to the original manager lifecycle deactivation path.

The current `NativeScriptEventRouter` walks mode values in ascending order.
A real mode-1 `combat_prepare` callback may synchronously dispatch
`combat_start`; that nested event reaches the mode-3 owner before the outer
`combat_prepare` dispatch reaches its mode-3 AoE callback. The owner supports
this nesting and cannot be closed during either callback.

## Runtime binding

Construction requires a nonzero logical SystemManager owner and a live
`ISystemManagerAoERuntime`. That runtime must resolve all values used by the
shared handlers against the same active Combat session:

- `ReadWord(manager + 112/+116)` and the scheduled actor array entries.
- The `combat_prepare` payload token to its original StartType word. The token
  is not an Android pointer, and a portable runtime must not dereference it as
  one.
- Each actor's original action rate, mutable action property, and group.
- GameDB float entries 24/25 and the shared Combat random stream.
- Manager finalization, temporary ordered-buffer retirement, and virtual slot
  `+4` dispatch.

`CombatSystemManagerAoERuntime` supplies the portable logical mapping. It
borrows the live `CombatSystemManagerEvents`, shared `CombatActorRegistry`,
typed `CombatFormulaCatalog`, and the session's `RandomNumberGenerator`; all
are mandatory. It uses the shared `CombatProbabilityCalculator` for the
critical multiplier/action-rate formula, writes progress to the actor facet,
maps Player/Monster registry kinds to original group 1/2, and forwards manager
slot `+4` to the manager event owner. Its StartType resolver must call the
active `CombatPrepareEventOwner::ResolveStartType`. The mode-3 callback opens a
scoped payload context, so exceptions and normal returns retire the token view
before control leaves the callback. No token is dereferenced as a host pointer.

The owner has no default service implementations. It subscribes only the two
mode-3 entries and exposes their router handles for readiness checks. The
mode-1 empty callback remains separately verified behavior; this owner neither
installs nor requires it as a production readiness signal.

The focused contract checks actual shared AoE ordering, typed payload lookup,
mode ordering, nested `combat_start`, the second mode-3 slot `+4` dispatch and
subscription retirement. Its test-only mode-1 observer demonstrates router
ordering and is not an application provider.

`CombatStartOwner` does not yet construct this adapter or its paired mode-3
event owner. Lifecycle composition still has to bind the real Combat RNG and
StartType resolver after the mode-1 prepare payload owner exists. This does not
cover active `combat_prepare` effects, player input, the full action loop, or
victory and reward handling.
