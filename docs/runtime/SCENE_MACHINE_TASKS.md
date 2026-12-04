# Scene-owned Machine tasks and graphics continuity

2026-11-09. Type5 Machine storage in SceneObjects is now a canonical SceneMachine
image with real typed GOM containers. The former sparse word map is not populated
or consulted for Machine fields. Shared parameter writes, interaction checks,
visibility callbacks, task dispatch and reports all read that same storage.
SceneObjectState's Machine scalar fields are read-only published views, refreshed
from the owner; they are not copied back to drive task state.
All Machines share the scene's logical address domain through existing per-owner
ObjectMemory facades. Separate Machines cannot accidentally reuse one logical
identity, and each facade must retire all its own mappings/allocations.

## Integration and layering

SceneMachine borrows the actual SceneObjects ActorPlayback and binds its embedded
animation view once. It owns task containers/storage, the existing action/reward
adapters and MachineTaskOwner. No second Machine playback is constructed. The
modern name allocation holds real object/action bytes without reconstructing the
original CRT allocator. Graphics retirement keeps this CPU object, task images,
playback binding, hints and inventory alive.

Shared GobObjectBase parameters run before the derived config pass. The config
adapter reuses GobMachine::LoadMainConfigAndTaskFlags, with the base callback
acknowledging that already completed pass. Visibility uses the shared Machine
clear-container/flag/auto-trigger policy. Scene root transforms remain in the
existing world-frame pass, matching the native Machine adapter's empty base
frame endpoint. Advance then runs actual animation and shared task updates.
Collision sampling consumes this same playback after updates.

BindMachines explicitly supplies real Inventory, EquipmentInventory, condition
backend, existing hint/audio services and event sink. Missing services do not
start a substitute task list. Type5 Interact dispatches the real trigger, reads
actual running flags instead of treating the raw trigger return as a boolean,
publishes uses and updates collision consumers. Ordinary script fallback is not
used. Exhausted chests are immediately excluded by interaction checks.

SceneMachine guards callback reentry/failure. SceneObjects checks the boundary
before a visibility request removes world/collision membership, so a sound callback
cannot partially detach the executing object before rejection. Machine callback frame reentry is
also rejected before other scene objects advance. Visibility cancellation clears
the actual task containers and follows the original animation/uses policy.

Machine drawable eligibility now includes type5. The high-level fallback frame
consumer likewise uses the actual Machine playback. The librw factory/world path
uses the same live resource and membership; no platform render API enters these
game interfaces. No UI renderer or layout is migrated.

## Verification

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/scene-machine-20261109/`.

- Linux and Android each pass six actual SceneObjects cases with 2,100 pose/frame
  records, byte-identical. Original Q01/Q01 and M01/1 GOB, models, TAB/ANM/messages,
  database and minimap resources are read directly by production C++ readers.
  Three original chests complete through Interact/Advance with exact rewards,
  consumed uses, final pose and CRC event identities. Cancellation and callback
  reentry reject without additional rewards or unintended world removal.
- Existing scene-object visibility, TAB order, paused default Machine and actual
  resource callback tests pass. The earlier 21-case task-owner report is unchanged
  byte-for-byte after sharing diagnostic inventory/hint helpers.
- Win32 shared Machine control tests pass. The reviewed original config/visibility
  bodies 5A25E0/5A2850 match canonical PAL4.exe bytes. No ownership/reconstruction
  completion counts changed.
- Four actual producer source commands pass Switch and NDK ARM64 syntax. ARM64
  uses the actual Android application producer graph, including chapter frame
  consumers. The platform-free public header check passes. No APK/application
  ELF/NRO was built or installed.

The extended `chapter_runtime_checkpoint --machine-task` runs actual original
Q01, internal players and H077 through librw offscreen at 800x600, silently.
The real chest is started through SceneObjects. Three checkpoints cover live
opening and a granted equipment reward awaiting the existing hint owner. Each
checkpoint recreates the Engine, exercises the existing failed-restore rollback,
then restores the same CPU owners and actual native resource state. Original
render caches, matrices, task state, inventory/event/hint observations and all
three RGBA frames match uninterrupted execution. Restore rereads no package
members. Side-by-side and unscaled absolute RGB difference PNGs are supplied for
each pair; differences are zero, with no masks/alignment/tolerance changes.

This is uninterrupted-librw versus restored-librw validation, not a live original
EXE chest/whole-frame comparison. The observed camera fixture is reused without
advancing original reference processes. It does not independently establish
original shading or every object's visible pixels.

## Remaining production acceptance

The default ChapterHost now calls CreateChapterSceneObjects during scene setup,
preparing Machine services before initial record visibility (see below).
MachineServices borrows the actual Inventory and PlayerEquipment::Stock, original
catalogs, InteractionHints and SoundServices. Inventory condition identities use
stable acquisition sequences, not database IDs or host pointers. Text formatting
uses the shared quantity/integer functions, including the money-only 0xFA path.
One-shot WAV requests enter the existing queue without replacing ScriptSound2d's
current handle. Type5 also receives the actual AtomicDistanceInstance owner.

The event ledger uses the same unsigned sorted/unique STL operation extracted
from NativeDialogSettingsSnapshot tree116. It is not a scalar GameDataEntries
substitute or a private RB-tree rewrite. Original 5CE300 bytes match the canonical
EXE. The ledger currently lives only for the host session, survives StopGame and
new-game, and is not yet persisted in portable pal4.set. The discarded set in
GA_SERIALIZE_FLAG is not repurposed. Cross-launch/global-settings lifecycle
equivalence remains open.

StopGame retires SceneInteraction/free movement, SceneObjects and MachineServices
before inventories, equipment, hints/audio, effect playback and renderer Clear.
Scene replacement uses the same borrower-first order. Host destruction also
explicitly retires those borrowers, covering failed loads without StopGame.

The new chapter_machine_contract calls the actual CreateChapterSceneObjects and
StopGame entry points on original Q01/M01 resources. Three chests grant seven
rewards into the actual player stock and item inventory, show seven actual hints
and enqueue ten original WAV one-shots. Four additional cases retire live opening
tasks through StopGame or host destruction; repeated empty StopGame also passes.
Linux and Android emulator CPU diagnostic reports match byte-for-byte. The Win32
native snapshot regression checks unsigned order, duplicate suppression, count,
lookup and rejection before initialization. Five actual producer sources pass
Switch and NDK ARM64 syntax checks. No application ELF/NRO/APK was built.

Evidence: H:/PAL4/artifacts/librw-original-targets-20261107/
clump-line-query-20261109/chapter-machine-services-20261109/.
This is real CPU chapter-service integration, not live original-EXE GPU/full-frame
or handheld application acceptance. The earlier GPU checkpoint evidence above
remains scoped to its existing uninterrupted/restored librw diagnostic fixture.

First-chapter chests default auto-touch0/repeat0. Construction-time task bindings
now close the missed initial Machine visibility dispatch: after playback/root
preparation each Machine invokes the existing shared visibility/trigger gate,
before world registration. Fourteen Linux/Android chapter reports are byte-exact;
controlled visible/hidden/exhausted/failure cases and librw Engine checkpoints
pass. See [MACHINE_INITIAL_VISIBILITY.md](MACHINE_INITIAL_VISIBILITY.md) for exact
original evidence, failed fixture records, image comparisons and scope.
General Machine reset/snapshot, reverse/followup, other task factories and
LocalFloat/Obstacle owners remain open. Failed partial BindMachines poisons the
scene and requires retirement rather than continuing a mixed bound/unbound scene.

Full original-EXE side-by-side acceptance, the historical 117-pixel gate, first
chapter and complete all-platform migration remain open. Android tests here are
CPU diagnostic helpers; live-task EGL recovery and Switch execution are not
claimed. Apple hardware validation stays deferred. Tests opened no game window,
took no focus and did not advance held original/emulator gameplay.
