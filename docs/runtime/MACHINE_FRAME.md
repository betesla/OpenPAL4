# Shared Machine frame composition

2026-11-09. `MachineFrame` invokes the existing shared
`GobMachine::UpdateRuntimeAndTasks` at original entry59FEC0. The body remains
unchanged. Read-only IDA instructions match canonical PAL4.exe bytes. This is
game orchestration requiring individual review, not a library exclusion or new
reconstruction-completion credit. No second Machine scheduling algorithm is added.

## Creating owner and services

The component borrows the real Machine image in ObjectMemory and the shared
ScriptObjectTaskRuntime. Its primary/context containers must be actual typed
members mapped at owner+258/+268 in that same address domain. Preflight checks
the consumed image fields, typed backing and live sentinel links before service
execution. Equal addresses from a different logical domain cannot substitute.
It does not construct/destroy containers or manufacture a task list.

Base-clump, animation, trigger, active-scene registration and minimap callbacks
are mandatory. A real owner must supply their actual services. In the existing
PC adapter, base-clump transforms belong to the scene world-frame pass; this
ownership decision is explicit in composition, not a missing-service fallback.
Trigger must route to actual task policy/factories; a successful placeholder is
not production integration. The frame adapter owns no model, UI, task or world.

The shared function always calls base-clump then animation, including pending
and idle frames. It updates primary before context, and only after both become
ready clears running, resets the pointer range and selects retrigger, use-count
return, active registration and minimap behavior. LocalFloat can bind its
`update_machine` to this adapter so task changes reach the same object image
before the original following function computes platform deltas.

Invalid time or invalid backing is a preflight rejection. A service exception
after entry poisons the frame to prevent replay of a partly executed update.
When composed through LocalFloatFrame, that exception propagates and poisons the
outer frame too. This is not rollback or scene recovery; those remain with the
creating owner. Owners retire these borrowers before task/graphics destruction.

## Verification and boundaries

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/machine-frame-20261109/`.

`machine_frame_contract.cpp` uses actual shared GOM containers in an explicitly
typed LocalFloat-sized image. Win32 uses native pointers/wrappers and the two
shared game functions; Linux/Android use MachineFrame followed by LocalFloatFrame
over actual mapped state. Ten scenarios over320 frames cover pending/idle,
primary/context progression, both-container ordering, retrigger dispatch,
remaining uses, active registration, minimap and pending-before-primary behavior.
Independent fixture assertions require real task ticks and exact service counts;
they do not accept two empty/no-op implementations merely matching each other.

The task lifecycle applies controlled +0.25X updates to the platform's actual
image, proving the Machine task update precedes LocalFloat delta sampling.
There is deliberately no controlled actor in this fixture. Actual DFF rider
following belongs to the separate root/following contract. Numeric words and
service order are compared raw; the absent actor's logical return address is
encoded as a semantic token. The fixtures do not create original XML task
factories, real animations/scene services or full avatar/bounds commits.

Portable guards additionally reject invalid time without invoking services,
containers from another address domain, and repeated updates after an animation
service failure propagated through the composed frames. Existing task-dispatch
regression remains a separate cross-storage test. These are controlled component
and composition results, not original-EXE live gameplay or first-chapter credit.
Numeric-only tests produce no screenshot comparisons and do not alter image gates.

Final Win32/Linux/Android x86_64 outputs are byte exact across all320 composed
frames; the prior128-scenario/16,384-update task-dispatch output is unchanged.
Four actual Switch production and four NDK producers with explicit ARM64 target
pass syntax-only checks. Portable public headers compile/run without a renderer.
The Android helper dependency audit contains no Windows DLL, and game PID22788
is preserved. `final-audit.json` binds source/binary hashes, original byte proof,
cross-storage results and the ABI checks. No app or reference process is restarted.

The complete creating Machine/LocalFloat owner still needs original construction,
configuration/task factories, media/script/reward/transform services, helper
touch/attach/detach and graphics lifetime. SceneObjects type2 remains unsupported.
UI, original full-frame/historical117-pixel acceptance, chapter1 and actual
Switch/ARM64/Apple runtime validation remain open. No application ELF/NRO is built.
