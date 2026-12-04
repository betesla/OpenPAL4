# Combat property chain

`CombatPropertyChainOwner` binds one property image to one registered Player or
Monster model identity. It retains a `CombatActorRegistry::Lease`, so the model
cannot be unregistered while its property chain or script callbacks are live.
The chain's 12-byte terminal is constructed by the same recovered
`ActorDamageAccessors` constructor used at the native actor boundary: Monsters
use `0x845e70` and Players use `0x846130`. Its logical address and fields live
in `ObjectMemory`; no host pointer is stored in a 32-bit game word.

The owner reuses `ScriptObjectFactory`, `ScriptPropertyChain`,
`ScriptPropertyForwarders`, `ActorPropertyCountCallbacks`, and
`ActorDamageAccessors`. It supports the native chain's verified
`group 1 / variants 1..4` EAST_B nodes and the empty `group 4/5/7, variant 0`
factory cases. Other populated status variants reject. Property queries,
action/command admission, construction, forwarding, and destruction all use
the actual linked nodes. The base 96/100/104/108 notification target preserves
the incoming result only after a valid model-backed actor and native-constructed
base terminal have been bound. EAST_B installation follows the shared property
ID `1` replacement behavior: it constructs and links the new node to the actual
base terminal, then retires the previous EAST_B wrapper chain.

Combat event operands are the original schema tokens: `1000 + basic-field
index` for reads and `2000 + script-binding index` for writes. Reads resolve
through the original field schemas to the live model's actor-state words;
`CA_HP` reads the current HP accessor. `CA_HP` and `CA_MP` writes convert the
incoming float to the native integer value and call the model's current-stat
setter, retaining HP state and event notifications. The M01 water-immunity
query reads the actual `EASA_WATER_IMMUNITY` property word. Other schema fields
outside the model's exposed state or setter contract fail explicitly.
`EAST_E` SET converts the input float to an integer and traverses property slot
272 to the live health-state setter. The setter uses the shared native state
algorithm and the existing model event receiver, including no-change and revival
ordering. The supported non-revive path propagates group 4 through the linked
nodes; actor slot 172's revive-status branch and zero-state skill cleanup
still reject. The standalone live-stats test and the original-data actor-start
contract passed; the latter verifies event 43 changes a Monster from state 1
to 3, emits the typed state event once, and does not emit on a repeated SET.
This does not validate the complete death sequence.
The verified native scalar index `2` maps to the real model's current word
`63`; its write is accepted only when the requested value already equals the
live state. Other scalar indices and changed live writes reject. In the M01
17057 -> 17011 -> 17001 -> 17006 path, callback 9105 runs against the copied
`ActorSkillActionSnapshot`; its property update stays in snapshot conditions
through `GameManagerPropertyAccess`. It does not rely on the live scalar
same-value path to apply a gameplay change.

The focused `pal4_combat_property_chain_contract` ran against original game
data and registered Player/Monster models and exited zero. Its log is
`H:/PAL4/artifacts/switch-librw-test-20261110/combat-property-chain-fixed-root.log`.
It checks all four shared forwarders, real water-immunity and HP queries, HP/MP
writes, EAST_B replacement/filter behavior, unsupported status rejection,
foreign-actor rejection, malformed forward arguments, and lease-protected
retirement. This is a controlled property owner contract, not a complete
playable battle or all-callback acceptance. For original status evidence and limits, see
[`../ports/windows_rw/package/combat_status_property_chain_native.md`](../../game/ports/windows_rw/package/combat_status_property_chain_native.md).

Action lifecycle forwarders 28 and 32 now also follow the original chain.
IDA vtable entries for both base nodes and all four supported status nodes
point to the guarded 56E530/56E540 forwarders. Focused cases cover a base node
and installed status nodes; they have not yet been run in the portable build.

Physical, EndAttack and Joint state queries borrow the same chain as
`CombatSkillExecution`. Actor virtual slots 144/152/168 dispatch property
slots 244/252/268 respectively. The four supported status vtables forward
those slots through 56E920/56E940/56E980; both base vtables use
56D1C0/56D230/56D310 to read actor +636/+640/+648, represented by current
words 74/75/77. Other status vtables remain unsupported and are rejected.
`CombatActorStateQueries::IsUnavailable` instead reads the live actor facet
state at +828 and uses the shared unavailable-state predicate; it is distinct
from the health-state query.
The ownership classifier reports `OWNERSHIP_REVIEW_REQUIRED` for the inspected
forwarder and base accessors. Tests now cover the base, each EAST_B variant,
and the live Monster death-state update; the original-data
`pal4_combat_property_chain_contract` ran successfully in the host build.
