# Shared Machine task ownership

2026-11-09. `MachineTaskOwner` composes existing `GobMachineTrigger`,
`GobMachine::BuildAndStartTaskRun`, inventory-condition and GOM task kernels.
It owns actual typed action/reward task images and their dispatch services,
borrowing the creating Machine's actual two constructed containers in the same
ObjectMemory domain. It does not create an empty task-list substitute, copy task
states into mirrors, call original Windows virtual addresses or implement a
second scheduler. The public interface has no native renderer dependency.

## Data flow and lifetime

The creating owner provides the exact original `PAL4_GameObject-machine`
subtree, real action/reward/inventory adapters and event callback. XML identities
index that borrowed tree and preserve child order. Condition iteration matches
the original next-child-by-name helper across unrelated siblings.

The shared builder preserves transform save, primary cleanup, pointer-range
erase, factory/parameter order, registration before Initialize and pointer append.
The current factory creates action3 and rewards7/8/9 with exact-sized typed
images. Other known task types explicitly reject; this is not LocalFloat support.
Records are mapped and bound once. Lifecycle callbacks invoke the existing shared
Enter/Update/completion/destruct methods. Ordinary Finish is the original empty
slot; reverse/followup is separate and not run automatically.

The shared trigger preserves inventory conditions before use consumption,
BeginWaiting before running flags, and marker4's actual event CRC. Object names
are read from the Machine's name identity in ObjectMemory; the callback receives
the original world-scene-name hash rather than a fabricated scalar game entry.
Trigger preserves the original raw return, including event-name cleanup result;
callers must not interpret it as a success boolean. Observe actual running/uses.

Build, trigger and task callback exceptions poison this owner against replay.
Callback reentry cannot destroy/rebuild the executing graph. Presentation failure
retains any reward already granted, matching original ordering. Clear retires
linked tasks and allocations orphaned by a partial append, but does not undo
inventory/events or clear poison. It retains Machine-owned pointer capacity and
container sentinels. Destroy this task owner before adapters, Machine storage,
containers or playback; the Machine owner later frees its pointer allocation.

## Verification

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/machine-owner-20261109/`.

The CPU composition contract reads original Q01/Q01 and M01/1 chest configs,
models, clips, message sidecars and database catalogs. It verifies actual source
uses1/marker4/auto-disappear0/repeat0. The real playback publishes into the same
Machine animation image, MachineFrame advances playback before task dispatch,
and the existing InteractionHints owner controls visibility. UI/audio rendering,
base-clump transforms and the real chapter event ledger are not exercised here;
sound/event callbacks observe calls and inject failures.

Linux and Android each pass 21 cases with 1,438 frame records, byte-identical:

- Each of the three original chest chains finishes with the exact expected item
  amounts/equipment definitions and holds the final open animation frame.
- Presentation failure retains exactly the first granted reward and prevents retry.
- Event sink failure preserves the original post-build/pre-execution boundary.
- Unsupported factory failure retains and retires the preceding real action task.
- Allocation failure between construction and list insertion retires an orphan.
- Callback reentry rejects before task-graph replacement or another reward.
- Two controlled conditions separated by the real tasks node prove same-name
  sibling traversal, refusal without consuming inventory/uses, then actual item
  consumption and the full chain after acquiring the missing item. The user-close
  operation explicitly dismisses condition hints before advancing this case.

All task registries, mappings and owned allocations are empty after retirement.
Windows x86 shared builder/trigger/inventory tests pass. Four IDA bodies
5A01A0/5A22C0/5A28C0/5F5F40 match canonical PAL4.exe bytes. The relevant source
paths were reviewed; no function ownership/completion counts changed. These are
component/source checks, not a live original-EXE interaction oracle.

Six production source commands pass Switch and NDK ARM64 syntax checks; no
application ELF/NRO was built. The public header compiles without renderer
headers. The existing hint contract also links/runs with only its script target:
the shared event-interface implementation was moved from arena to script, where
InteractionHints needs it, and the task target declares its script dependency.
No UI algorithm or renderer was migrated.

## Remaining production acceptance

2026-11-09 follow-up: the actual SceneObjects canonical image and Interact/Advance
integration now exist, with real-resource CPU and librw live-task checkpoint
verification. See [SCENE_MACHINE_TASKS.md](SCENE_MACHINE_TASKS.md). The earlier
integration checklist has been superseded: ChapterHost now binds the same real
inventory/equipment/hints/audio owners and shared unsigned session event ledger.
SceneObjects uses the canonical typed representation, not the former sparse map.
Live-task StopGame and host destruction are covered by real chapter-service tests.
Global event persistence, general Machine reset/snapshot and original full-frame
acceptance remain open; see the current scope in SCENE_MACHINE_TASKS.md.
Reverse/followup and task types beyond this factory remain open.

Full librw GPU/live-PC side-by-side verification, the historical 117-pixel gate
and first chapter remain open. The existing original reference processes were
not advanced; no game window was opened or focus taken. Apple validation remains
deferred until hardware is available. This component result does not establish
all-platform or whole-game completion.
