# Player Manager Equipment Restore

`RestorePlayerManagerEquipmentState` consumes the six schema fields at
`0x920..0x934` from each Player document after the archive's Inventory section
has populated the exact `PlayerEquipment::Stock()` owner. Every nonzero decoded
sequence must resolve to an existing saved `EquipmentInstance`; the restore
does not call `Acquire`, copy definitions, or create a second equipment
catalog.

The ERES text follows native `NativePlayerLoadFields::ApplyEquipment`:
`ScriptInventoryText::ForwardParsedValue` uses `std::atoi`, then
`InventoryItemSlots::SetIndexed` writes the sequence into the bounded six-slot
`PlayerEquipment` owner. As in native loading, the EA_NAME suffix is not parsed
or compared. A malformed or alternate label therefore follows the original
integer-prefix behavior. A nonzero sequence absent from the already-restored
stock is rejected before any Player state changes.

The apply order is Player progress, Role/InTeam fields, ERES slot setters, saved
HP then MP through `GameObjectPropertyAccess::SetIndexed136`, and finally the
HostServer/forbidden collections. The HP setter uses the shared
`CombatActorStatus` health update, matching `GameConfigLoader`'s final setter
sequence. ERES loading mirrors the native direct slot setter: it does not call
ordinary `PlayerEquipment::Add`, recalculate equipment statistics, acquire an
item, or invent item records. The saved Player statistics remain authoritative.

The canonical save contract restores actual inventory stock before applying
each slot's ERES text and verifies that no equipment instance is added. It also
checks that a missing nonzero sequence rejects without changing slots, stats,
Role, collections, or inventory state, and that a noncanonical suffix remains
accepted when the shared atoi parser yields an owned sequence.
