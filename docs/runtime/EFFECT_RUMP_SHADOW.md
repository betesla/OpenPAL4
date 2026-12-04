# Strip RumpShahdowTask owner

`EffectRumpShadow` binds the shared original task configuration, initialization,
activation, update and stop functions to actual `EffectStrip` instances. The
source Strip and its XML configuration outlive this owner. The caller binds its
queue callback to the owning Dialog and must render each queued child with its
own mesh, render state and appearance, using `ChildTransform` as the complete
world-frame snapshot. Applying that matrix as a parent transform would multiply
the original Strip's local transform a second time. `FrameUpdateObjects` in
this adapter validates the snapshot destination; it does not propagate an RW
frame. The renderer must consume the saved matrix. During the Dialog object
update phase the caller invokes `AdvanceChildren` separately from task updates.

The original H_XS019 task targets the `tdt` Strip and requests eight children,
24 snapshots per second and 0.5 second lifetime. Initialization creates the
pool from the same original XML, starts every child transparent, and activation
queues each child. On an update the shared task rotates the last record to the
front, takes the source frame/color snapshot and applies its original alpha
fade. Stop hides and retires all children and frees task records; the pool stays
with the owner for subsequent task initialization and is destroyed with it.
The caller must stop tasks before releasing the source or its Dialog services.
As in `StripCollection::Update`, an existing nonempty pool is reused without
resizing even if a later task requests a different count. An out-of-range child
request fails initialization; the adapter releases task records from the failed
attempt and retains the source pool.

`effect_rump_shadow_original_contract.cpp` checks the real H_XS019 document,
pool, snapshot ordering, fade, queue retirement and reuse. The Dialog task,
child queue and group renderer are now connected to that owner. The extended
Dialog task and child-queue contract passed against original H_XS019, as did
controlled Magic 5702 through Skill 7702 and Combat cleanup; see
`H:/PAL4/artifacts/combat-mainline-20261111/rump-shadow-dialog-root-20261112.log`
and `H:/PAL4/artifacts/combat-mainline-20261111/magic5702-shadow-root-20261112.log`.
These controlled action runs do not establish a natural battle.

The HOST `pal4_effect_rump_shadow_gpu_contract` also passed on 2026-11-12.
It loads the complete original H_XS019 plan (13 root objects, 15 including
nested objects), binds the actual Arena message receiver and original sound
command services, and draws through EffectGroupRenderer at 800x600. At frame
53 all eight queued child Strips have nonzero alpha. Their independent GPU
layer draws 16 triangles and 7,570 nonblack pixels. Stopping the effect removes
exactly eight commands and 16 triangles from the complete group (20/464 to
12/448); the absolute RGB difference contains 7,451 changed pixels.

Other original objects remain visible during pending retirement. After 242
normal updates the pending Dialog returns to its cache and the group renderer
has no commands or GPU resources; object counters balance after the playback
owner is destroyed. No extra Clear is used to manufacture this retirement.
The elevated diagnostic camera uses yaw/pitch/roll {0,45,0}; the initial
zero-pitch camera viewed the ground-plane Strip edge-on and was an unsuitable
test view. This is rendering and lifetime verification, not original-PC image
parity, physical audio playback, or Switch hardware validation.

Evidence and raw absolute RGB difference images:
`H:/PAL4/artifacts/combat-mainline-20261111/rump-shadow-gpu-eight-20261112/`
and `rump-shadow-gpu-eight-root-20261112.log` in its parent directory.

The activation-before-cleanup boundary additionally follows original
0x622D70 / 0x630600: Stop may remove a child that has not yet been queued.
The Dialog treats this absent removal as a no-op, retaining duplicate-add and
foreign-owner checks. The original-data contract covers initialization followed
by Reset before activation and exception unwinding without masking the original
external exception; this does not prove all process-level fault recovery.
