# Shared script-object task dispatch

2026-11-09. The PC `NativeScriptObjectRuntime` already adapts the shared
GomTaskBase/GomTaskContainer scheduler. Its hard platform dependency was direct
integer-to-pointer access to two typed state records, plus direct string copies.
Those accesses are now isolated; the dispatch/lifecycle implementation has moved
to `game/core/scripting/script_object_task_runtime.cpp`, compiled by PC and portable hosts.
This extracts existing game orchestration, not a replacement task algorithm.

## Boundary and ownership

`ScriptObjectTaskRuntime` retains the same container initialization, list
operations, registration, custom wait predicate, lifecycle retention during
Delete, timing and callback order. `IScriptTaskStateViews` supplies actual typed
GomTaskContainerState/GomTaskBaseState references. It owns no task images.
The native wrapper keeps its original direct pointer access and memcpy policy.
Existing native names remain available; the lifecycle name is a compatibility
alias for the shared interface. There is one dispatch implementation.

Portable `TaskStateViews` borrows stable typed states mapped in ObjectMemory.
`MapBorrowedBytes` maps their real object representations without casting a word
array into a different C++ object type. A container can be an actual typed member
inside a larger Machine image; it need not have a separate allocation. Word and
byte reads/writes reach those same fields. Only little-endian typed PAL4 images
are supported. Existing word-array and owned-allocation paths remain available.

Binding validates physical backing identity, not just equal field values. An
equal-valued mirror is rejected, and one typed task/container cannot have two
logical identities in the same view service. Each lookup revalidates its mapping.
Unmapping invalidates access even while the C++ state still exists. The owner
must unbind/unmap before destroying or moving its C++ image; these checks do not
make dereferencing an already destroyed object safe. Cross-facade unmap/free,
borrowed-image Free and out-of-bounds accesses remain rejected.

This service does not add automatic task/image destruction or a new retry,
reentrancy or exception policy to the original scheduler. The creating owner
must retain images/services and perform their original cleanup order.

## Validation scope

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/task-core-20261109/`.

`task_dispatch_contract.cpp` runs 128 deterministic three-task scenarios through
16,384 queue updates, collecting 16,640 snapshots. Native Win32 uses actual
pointers and the retained native wrapper; Linux and Android x86_64 use the new
shared runtime over mapped typed images. Every numeric timing/phase/active word,
callback count and logical link/context identity is byte exact. Address-valued
links are encoded by task identity; numeric fields are not normalized or given
tolerances. Coverage includes predecessor waits, absolute waits, immediate and
blocked modes, a derived wait override, zero-delta frames, automatic and forced
cleanup, name/list allocation release and lifecycle registration guards.

The portable contract additionally checks typed member offsets within a larger
image, live word/byte coherence, rejection of mirrors/duplicate identities,
stale mapping access, foreign unmap, range bounds and allocation accounting.
These are controlled scheduler/storage fixtures. Both sides reuse the same game
scheduler, so they do not independently establish original-EXE gameplay, actual
Machine tasks, random behavior or the whole chapter. No original reference
process is advanced to obtain these results.

The actual native Machine, behavior-task and script-event-scheduler consumers
also compile against the extracted wrapper. This is an object compilation check,
not a complete PC application link/run. The public portable headers compile
without a renderer. Android/Switch ABI checks remain separate from device runs.

Three actual Switch production producers and three NDK producers with the
target explicitly changed to ARM64 pass syntax-only checks. The Linux/Android
actual-resource regression retains all 48 controlled following cases and 7,200
collision/root query golden records. Backend and borrowed-context renderer
contracts pass. The chapter contract still returns1 for historical117-pixel
actor/composition differences and completes cleanup. Five RGBA outputs are byte
exact to the prior build, with side-by-side and absolute RGB difference images
under `render-regression-final/chapter/`. These are previous/current regression
comparisons, not new original-EXE full-frame acceptance. Android PID22788 is
preserved; no application ELF/NRO, APK install or reference-process input occurs.

## Remaining Machine/LocalFloat integration

The subsequent [Machine frame composition](MACHINE_FRAME.md) reuses this runtime
for the original primary/context progression and binds it to LocalFloat delta
sampling in controlled component tests. It does not supply the creating owner
or task factory/services listed below.

This removes the need to create a second task dispatcher for the portable
Machine owner. That owner still needs its typed constructed image, retained
configuration and task factories, actual media/script/reward/transform services,
trigger/reset/reverse behavior and ordered destruction. LocalFloat additionally
needs helper attach/touch/detach and the existing frame adapter bound to those
real services. SceneObjects type2 stays unsupported until that owner is complete.
UI migration, original full-frame/historical117-pixel acceptance, chapter1,
Switch/ARM64 device and Apple runtime validation remain open.
