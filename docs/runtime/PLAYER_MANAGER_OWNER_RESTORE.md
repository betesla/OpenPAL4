# Player Manager Owner Restore

`RestorePlayerManagerOwnedState` restores the Player fields whose portable
owners are `ScenePlayerCombatSource` and `PlayerRoster`. It requires the real
four-role roster to be prepared and graphics-live. It stages all four owner
states before committing them.

The mapping follows `NativePlayerFieldSchema` and `NativePlayerLoadFields`:

- `Role` text offsets 0, 16, 32 and 48 restore the four Role strings.
- Favor words at offsets 64 through 76, `PLAYER_TYPE` at 80, and physical
  target/range words at 88 and 92 restore `PlayerRoleState::words`. Word 5 is
  not present in the Player schema and remains owned by the loaded database
  Role record.
- Role sound strings at offsets 96, 112, 128, 144 and 160 restore the five
  sound fields.
- The five HostServer DWORD arrays map to `PlayerCollections::indexed`; its
  five 8-byte key/value arrays map to pair-shaped `properties`; the trailing
  DWORD array maps to `learned`. The `ForbidenSkill` list maps to `forbidden`
  without reordering or deduplicating values.
- Player field `InTeam` at slot offset 2824 maps to
  `PlayerSlot::inventory_enabled` using the native nonzero test.

These layouts are consumed by `ActorManagerPlayerDataTransfer::CopyRoleData`
and `CopyCollections`. The key/value records remain two DWORDs per entry.
Restore does not infer equipment, initialize empty collections, or invent
camera values. The caller must have restored Inventory before using the Player
role state. This owner step does not yet apply ERES equipment text or invoke the
native per-field Player callbacks, inventory validation, or script side effects;
it is a bounded state-ownership slice and does not complete live save loading.

The save contract checks all restored Role and collection values through the
existing copy consumers, verifies the database-owned Role ID survives, and
rejects a malformed fourth role without mutating any live owner.

## Equipment and navigation integration verified on 2026-11-11

The separate `RestorePlayerManagerEquipmentState` orchestration now restores
the native numeric ERES prefixes through shared `atoi` parsing and indexed
owned slots, then the original HP/MP setter tail and collection owners. It
also synchronizes saved party priority to the actual roster owner before
navigation runs. It does not use ordinary equipment acquisition or a stat
refresh to reconstruct already-saved numbers.

Root rebuilt and ran all75 original saves with Inventory restored first;
the save contract compares all84 current words per role, equipment sequences,
collection owners and byte-identical archive suffixes. This fixture contains
zero leader-priority swaps. A separate controlled two-member test executes
the shared `PlayerManagerLeaderTransition::Switch` and verifies the exact swap
without excluding priority word82 from comparison. Evidence:
`H:/PAL4/artifacts/switch-librw-test-20261110/player-save-equipment-root-final.log`
(exit0). Full live scene/cache/camera/controller application and menu LoadSlot
are still unverified; this is not full save/load acceptance.

The original ArenaCache miss is valid: the active ARENA is stored separately
from visited-scene snapshots. The eventual portable scene caller must apply
the existing restore stage before scene entry, preserving miss behavior.
No extra native-only forwarding wrapper is required for that future wiring.
