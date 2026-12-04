# Machine inventory and reward adapter

## Priority from original resources (2026-11-09)

`machine_config_inventory.cpp` reads original database scene rows and resolves
full scenedata.cpk paths through production C++ readers and native-selected XML
children. Package leaf names must not be mistaken for full member paths.
292 unique database-referenced paths yield 258 GOB files, 3,847 objects,
825 type2/5/10 objects and 1,387 task definitions. The 34 absent members and
263 missing task sections are recorded explicitly. This is database-referenced
coverage, not all archive members or proof of runtime reachability. Linux and
Android inventory outputs are byte-identical.

First-chapter Q01/M01 has no type2 LocalFloat objects. Its type5 Machines are
three chests: Q01/Q01/item101 and M01/1/item101,item102. Each starts action3
OM07, repeat1, followed by seven total type7/8 rewards. Complete these owners
before later-chapter moving platforms. Type2 stays unsupported in production;
do not substitute static objects or empty task lists.

## Shared implementation and ownership

MachineRewardRuntime implements existing IGetItemTaskRuntime; the algorithm
remains shared GetItemTask. It borrows real Inventory, EquipmentInventory,
ObjectMemory, typed task views and ScriptObjectTaskRuntime. No UI is migrated.
Existing owners must supply actual hint, sound and visibility services; the
creating owner must retire task storage.

InitializeMachineReward is also used by the native adapter. Types7/8 map to
kinds0/1 with id/amount; type9 maps to kind2, id0, money amount. Invalid types
reject before state mutation. Equipment grants exactly one instance regardless
of configured amount. Item/money amounts retain signed32 interpretation.
Existing inventory/equipment kernels are reused.

Original ordering grants before showing the hint. Presentation failure cleans
temporary text but does not undo the reward; Machine frame ownership must prevent
replay after partial execution. Delete delegates real unbind/unmap/storage
retirement to the creating owner.

## Evidence and limits

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/machine-config-20261109/`.

- linux/ and android/: exact inventory outputs, including missing paths/sections.
- reward-linux.jsonl and reward-android.jsonl: 14 byte-identical component cases:
  seven original rewards, equipment amount9 granting one, positive/negative money,
  missing item/equipment, absent owner and failure after grant. Original catalogs
  and actual typed task storage are used; presentation is controlled.
- original-review/: six IDA bodies (595A20/40/60/80,595CE0,5A01A0) match canonical
  PAL4.exe bytes. Ownership classifier requires game review; no ownership or
  reconstruction completion count changed. Review confirms reward mapping,
  one-instance equipment, hint arguments and completion gating.
- Win32 shared GetItem contract passes; actual native consumers compile.
- switch-syntax-final/ and android-arm64-syntax-final/: real producer commands for
  reward adapter, shared GetItem and text formatting, syntax only.

PC and Android archive SHA256 values agree:

| File | SHA256 |
| --- | --- |
| scenedata.cpk | 1cec9484ab148144e8db398f07a400221e99d403aea1276aa9c5900ed8237136 |
| database.cpk | b07b2fe77c0f36e67b4d93001b2046b87643ff540093cdda16832b165d1687ce |

The following action component now also forwards shared ActionTaskObject to
actual chest playback; see [MACHINE_ACTIONS.md](MACHINE_ACTIONS.md). Its passing
component result does not replace full creating-owner integration.
The combined task owner subsequently reuses the shared builder/trigger and both
adapters; see [MACHINE_TASK_OWNER.md](MACHINE_TASK_OWNER.md) for its 21-case
component acceptance and remaining SceneObjects/chapter integration.

These establish component integration and cross-platform consistency, not an
independent live-PC chest interaction oracle. Action3 playback, shared builder
and trigger, task factory/followup and creating-owner lifetime remain to connect
and validate together. SceneObjects still rejects Machine interaction rather than
pretending success. Full chapter, original full-frame acceptance and the historical
117-pixel gate remain open. No UI migration, Apple validation or Switch execution
is claimed; no application ELF/NRO built. Apple validation is deferred until
hardware is available; existing-device work continues.
