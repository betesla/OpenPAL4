# LocalFloat frame adapter

The [Machine frame composition](MACHINE_FRAME.md) now supplies the shared
primary/context frame entry over the same mapped owner image. Its controlled
task-container fixture proves task updates precede LocalFloat delta sampling;
the complete original task factory/actor/scene-service owner remains unbound.

The subsequent [shared task runtime](SHARED_SCRIPT_TASK_RUNTIME.md) extracts the
existing PC dispatcher over native or typed logical state views. It is the
reuse boundary for the missing Machine owner, not a completed task factory or
an automatic replacement for the controlled Machine callback in this fixture.

2026-11-09. `LocalFloatFrame` reuses the existing shared
`GobLocalFloat::UpdateMachineAndActor` (original game entry 59D280). The original
function's byte/instruction proof is retained in the root-rotation investigation.
It does not reimplement the movement/following algorithm or own Machine tasks.

## Ownership and ordering

The adapter borrows the actual platform image in ObjectMemory's shared logical
address domain. A production Machine service must update that same image; a
private copy, animation-only update or successful no-op is not a valid binding.
Current actor resolution is deferred until the shared game function selects the
controlled actor, so leader changes do not pin a stale actor/resource at creation.
The actor/clump/frame logical identities must match the actual resource links.
Actor root/rotation query are numeric portable endpoints; platform graphics
types do not enter this API.

Game callbacks remain responsible for GameResourceManager translation/rotation,
position commits, bounds, minimap/grid and floor policy, just as in the PC native
adapter. Every endpoint is mandatory. This module cannot provide a replacement
Machine runner, manufacture an actor or skip a missing game service.

The shared function preserves the original early return for rotation-only
platform change, no rider, and absent controlled actor. When following, it
applies actor translation, subtracts the platform pivot, rotates Y, restores the
pivot, notifies Frame, queries actual root axis/angle, and commits the selected
actor position/rotation before grid/floor callbacks. The adapter caches only the
modelling matrix returned by these actual root mutations to serve the original
Frame+0x40 position reads. It never reconstructs the root from gameplay Euler
fields or queries an LTM.

The existing root event API had only FrameTranslate/FrameRotate, which notify
Frame immediately. LocalFloat uses MatrixTranslate/MatrixRotate first, then
explicit FrameUpdateObjects. New `matrix_translate`/`matrix_rotate` operations
therefore mutate actual modelling/instance/render-mirror matrices without
touching cached LTMs, hierarchy dirty lists or the spatial revision. The final
Frame event performs the notification. Existing Frame events keep their behavior.

Invalid elapsed time is rejected before task execution. Reentrant frames are
rejected. Any exception after a frame begins poisons this adapter; retry cannot
replay a partly executed Machine/game update. This is not transactional rollback
of the Machine, actor, graphics or scene; recovery belongs to their creating owner.

## Component verification and limits

Evidence:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/localfloat-frame-20261109/`.

`local_float_follow_contract.h` runs the same shared game frame function through
an independent public-SDK runtime and the production portable adapter over six
actual original DFF resources. Eight controlled cases per resource cover the
three early-return branches, translation, both signed Y rotations, 180-degree
queries and nonzero pivots. Each result transports the actual root matrix,
position/rotation callback arguments, platform delta, return branch and callback
sequence. Numeric words are raw; the no-actor return's logical control identity
is encoded as a semantic token because host addresses are not numerical results.

These fixtures deliberately supply controlled Machine updates and record actor
commit arguments. They do **not** validate a real Machine task producer, the full
GameResourceManager bounds/actor commit integration or original live gameplay.
They are a component boundary check, not a first-chapter acceptance result.
Matrix-only events additionally require unchanged actual cached LTMs/private
Frame flags/dirty roots/spatial revision. Invalid-time and recursive-service
failure tests prove preflight rejection and prevention of a second task dispatch.

Final SDK/Linux/Android x86_64 runs pass all 48 controlled frame cases byte for
byte, and all 7,200 existing collision/root-query records remain unchanged.
Six Switch production commands and six NDK commands with explicit ARM64 target
pass syntax checks. Backend/resource and borrowed-context renderer contracts
pass. The ordinary chapter contract still returns1 for environment0,
actor117/combined117 historical differences; all cleanup checks complete.
Its five RGBA outputs are byte exact to the preceding build. Every comparison
has a 1600x600 side-by-side and an 800x600 absolute RGB difference image under
`render-regression/chapter/`; these are previous/current regression pairs,
not a new original-EXE same-frame acceptance claim.

The same runs retain 7,200 root queries and unchanged collision golden bytes.
Switch/Android ARM64 checks remain syntax-only; no application ELF/NRO is built.
Actual SceneObjects type2 activation still requires Machine construction/config,
task services, helper registration/touch latch and detach/graphics lifetime as
one owner. It stays explicitly unsupported until that wiring is complete.
UI, historical117-pixel/full original-image gates, chapter1 and device/Apple
acceptance remain separate and open.
