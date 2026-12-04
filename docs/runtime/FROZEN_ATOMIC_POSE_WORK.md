# Frozen Atomic pose work

2026-11-09. A queued or callback-driven Atomic draw applied/restored every
render-node palette and every geometry flag in the Clump. For the canonical
player101,126 draws caused4,223,016 actual matrix assignments in one complete
submission. These assignments were backend render state, not game animation.

## Resource boundary

`NativeActorResource::SetAtomicFrames` now applies only the selected native
render node's hierarchy palette. Both whole-pose producer updates and frozen
draws reuse this one assignment implementation. A frozen command also applies
only that Atomic's actual source geometry flags. Geometry sharing remains real:
the selected geometry is restored to the caller's current flags afterward.

The immutable command snapshot still retains the source pose, geometry flags,
instance matrix, material subset and resource owner. Application/restore uses
the same matrix conversion and root-transform library APIs as before. Other
Atomic palettes remain in the current caller pose, and the selected palette and
shared geometry restore to that pose even if it changed after enqueue. No source
Frames, LTM getters, original8450/8452 callbacks, queue distances/order, shader,
skin weights, animation clocks or game policy change. Deferred commands still
survive caller rebuild/destruction and retain their device lease.

## Measurements and gate

ActorRenderStats adds `frozen_pose_matrix_writes` and `frozen_atomic_draws`.
They count actual work, including application and restoration, for both deferred
and immediate frozen callbacks. Normal producer updates are excluded. Values
are cumulative for one renderer lifetime and reset after Build/graphics restore;
they are diagnostics, not persisted gameplay state or per-frame timings.

The same actual131-callback fixture (117queued,126drawn) measured:

| Implementation | Matrix assignments |
| --- | ---: |
| Whole-Clump application/restore | 4,223,016 |
| Selected-Atomic application/restore | 33,516 |

This is126times less matrix-copy work, a99.206% reduction for this resource.
It does not establish a126times faster frame or60FPS on Switch. The existing
PC/Switch time-based performance gate remains separate; no new Switch timing or
NRO is produced. A CPU work gate in the actual actor contract limits one complete
source palette per actual Atomic application/restore, rejecting the quadratic
whole-Clump implementation without depending on a particular elapsed time.

## Diagnostics and tests

ChapterSceneRenderer exposes neutral PlayerStats/ActorStats getters. Android's
existing DEBUG_POSE includes `render_work` for the controlled player and each
arena actor, alongside context_generation and the existing captured state. These
reads do not synchronize matrices or advance gameplay. Compare counter deltas
only within the same resource/context; one pose request snapshots CPU state and
captures the requested next GPU frame, not necessarily the same simulation frame.

Actual contracts cover material mutation, newer caller pose/flags after enqueue,
caller rebuild/destruction, callback release, resource/device retirement,
per-Atomic immediate/deferred pixels, and ChapterHost graphics failure/retry.
Original Q01 membership/sphere/order and120/301 full mixed queues remain strictly
compared. Every image comparison retains side-by-side and absolute RGB differences,
without masking, registration or tolerance. Public header compilation ensures
upper interfaces retain no platform rendering types.

Evidence: `H:/PAL4/artifacts/librw-original-targets-20261107/frozen-pose-work-20261109/`.
`before-source/` preserves the measured instrumented old implementation;
the actual counters are emitted by both runs. This is not an estimate from
source node counts. Original whole-frame/117-pixel gates, complete monster entry,
shadow/effect consumers, first chapter and hardware/Apple validation remain open.

The final Android x86_64 APK was installed and read back exactly. Normal original
CSB new game reached dialogue4; real EGL1→2 recreation retained the same process,
paused gameplay and exact pixels, then rendered a real single step. DEBUG_POSE
from that new context reported126 frozen draws and33,516 matrix assignments,
matching the Linux operation count. The GPU capture contains126 draws at800×600
with exact binary readback. This verifies the actual installed path and diagnostic
fields, not Android/Switch frame-time improvement or ARM64 hardware acceptance.
