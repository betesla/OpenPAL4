# Combat action rate property

## Verified implementation path

`CombatSystemManagerAoERuntime::ObjectRate` in
`src/combat_system_manager_aoe_runtime.cpp` delegates to
`CombatProbabilityCalculator::CriticalDamageMultiplier`.
`CriticalDamageMultiplier` requests actor stat index 5 and evaluates
`GameDB[10] - GameDB[11] * stat`, with a `0.01f` result when the raw value is
negative. This formula and the stat index are recorded for `0x57daf0` in
[`../docs/functions/0x570000.md`](../research/functions/0x570000.md).

The runtime adapter implements that request with
`ActorDamageAccessors::GetWord344(actor, 5, runtime)`. The accessor reads
`actor + 344 + 4 * index` for indices 0 through 7, as recorded for `0x56bfc0`
in [`../docs/functions/0x560000.md`](../research/functions/0x560000.md).
For index 5, the byte offset is `344 + 4 * 5 = 364`.

The portable model adapter maps this address to model property word 6:
`ReadWord` computes `(address - actor_base - 340) / 4`, so offset 364 becomes
`(364 - 340) / 4 = 6`. Both `CombatPlayerModel::CurrentPropertyWord` and
`CombatMonsterModel::CurrentPropertyWord` read that index from their current
property storage. The Player regression in `tests/combat_actor_start_tests.cpp`
uses a live registered Player whose experience (`CurrentStat(5)`) differs from
property word 6, checks the computed rate, then changes experience and checks
that the rate is unchanged.

## Original-instruction evidence

The original `launch.exe` has now been checked with narrow-address `objdump`
reads. At `0x57db09`, the code pushes stat index 5; `0x57db11` calls actor
vtable offset `+0x30`. Source `ActorManagerDataLifecycle::Initialize` and its
function-page entry identify actor vtable `0x844a68`; the original table's
`+0x30` entry at `0x844a98` points to `0x52f2b0`.

The original `0x52f2b0` body loads actor `+0x320` and invokes that property's
vtable offset `+0x94`. `ActorDamageAccessors::Construct` and the `0x56bf80`
function-page entry identify property vtable `0x845e70`; its original slot at
`0x845e70 + 0x94` points to `0x56bfc0`. The original `0x56bfc0` body reads
`actor + 0x158 + 4 * index`, equivalent to decimal offset `344 + 4 * index`.
This verifies the binary dispatch chain and the index-5 actor word read.

Raw command output, table bytes, disassembly bytes and EXE SHA-256 are preserved
in [`action-rate-original-proof-20261112`](/H:/PAL4/artifacts/combat-mainline-20261111/action-rate-original-proof-20261112/README.md).
The final actor-word-to-portable-model-property-word-6 translation remains a
portable adapter/model mapping, tested with a real Player; it is not claimed as
an original binary object-layout fact. The original binary was inspected
offline; no game was launched.
