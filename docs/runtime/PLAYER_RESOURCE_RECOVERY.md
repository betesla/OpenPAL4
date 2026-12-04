# Canonical player graphics recovery

This is an explicit resource-lifecycle adapter, not a new gameplay algorithm,
a savegame format, or automatic ChapterHost device recovery. It reuses the
existing portable PlayerRoster, PlayerActions, original-CSB path and complete
main/shadow component checkpoints. Platform types remain below RenderBackend.

## Ownership and preparation

PlayerRoster retains the same ActorResourceStorage allocation and shared_ptr
control block across retirement. Restore candidates must prove both identities;
an alias with a foreign ownership block is rejected. PlayerActions retains its
actual ActorPlayback instances, animation/cache/wait state and clocks. The
resource scope rejects uncoordinated native pose-only slots.

SuspendResourceGraphics validates/captures the complete component states before
freezing the roster/actions and detaching producers. The source world/resources
can then retire. Logical scene-entry flags are preserved: recovery does not
replay Enter, enable shadows again, select animations, or sample another clock.
Clear releases resource owners before their canonical storage.

PrepareResourceGraphics owns an exclusive transition lease. CPU producers remain
detached while candidates exist. Validate checks retained storage, main/shadow
state, UV policy, cached model and explicit mode without world membership.
Destroying the plan cancels candidates and releases the lease, leaving the CPU
frozen for retry. PlayerActions destruction cancels any surviving plan before
playbacks and their source references die; stale external handles reject use.

## Chapter boundary

CaptureRuntimeStateWithShadows preserves original CPU shadow assets/hook names
and UV absence metadata without retaining GPU owners. RestoreResourceRuntimeState
rebuilds the renderer resource domain without publishing global Frame caches.
Other object/NPC producers must be restored by their existing owners first.
PlayerCompleteResourceRestoreFactory creates the canonical player main/shadow
binding against the new world and retains the actual roster allocation.
ResumePlayerGraphicsWithShadows prepares players, restores the entire Frame
inventory, then invokes the private nonthrowing commit. Any Frame validation
failure cancels the candidates without thawing CPU producers.

The old actor-only player and full-renderer restore APIs keep rejecting canonical
player snapshots. Automatic whole-ChapterHost recovery remains guarded until
all domains have one coordinated prepare/commit boundary. This adapter alone
does not freeze monster/effect/audio/game-clock owners or authorize simulation
while retired.

## Evidence and limits

Evidence: H:/PAL4/artifacts/librw-original-targets-20261107/player-resource-recovery-20261110/.
Final results and source identities belong in final-audit.json. The diagnostic
uses the actual original-CSB new-game path to first dialogue, two successful
Engine replacement cycles, a third prepared-source destruction cycle, foreign
shared ownership rejection, cancellation, reentrance and late Frame failure.
Each image comparison includes native-size side-by-side and absolute RGB diff.
Early failed diagnostic runs are retained separately; they are not acceptance.

No original reference process input/restart/memory write, game APK/NRO build,
UI migration or new private RenderWare algorithm is part of this change.
Original whole-frame, cross-driver, Q06 whole-frame/gameplay, first chapter and hardware/Apple
acceptance remain separate open gates.

## Verified execution (2026-11-10)

SDL, native EGL and Android emulator127.0.0.1:5573 each passed two complete
Engine retirement/recreation cycles from original-CSB first dialogue, then a
third Engine cycle cancelling a live plan by destroying its actual PlayerActions
source. EGL/Android also replaced the native context each time. Canonical
allocation/control-block ownership, actual playback identity, CPU reports,
main/shadow states (including actual mask pixels), full Frame/camera/dirty-root
inventory, cancellation and retry all passed. EnterResource after recovery was
verified not to replay logical entry or change the restored shadow state.

Mandatory image gates:12/12 RGBA-exact (two scenes plus two masks per provider).
All12 have native-size pair and absolute RGB diff PNGs. Extra cross-provider
scene checks are0/4 exact and remain FAIL; this is resource-lifecycle acceptance,
not original EXE whole-frame acceptance or cross-provider parity. The early
sdl-final/sdl-verified/debug runs retain a test-observer null-handle failure;
per-cycle reacquisition and a fresh diagnostic compilation resolved it. Only
*-accepted outputs belong to the final acceptance set.

Android ARM64 syntax: six production sources plus diagnostic passed. Actual
Switch devkit syntax: six production sources passed. Existing four-player
actor-only lifecycle, canonical first-scene automatic-recovery guards, and CPU
public-header checks are recorded separately in regressions.json.
No game APK/NRO was built or installed. No commits were made.

The object/NPC/player prepare/Frame/commit sequence now has an explicit shared
coordinator; see [SCENE_FRAME_TRANSACTION.md](SCENE_FRAME_TRANSACTION.md).
The active canonical-player ChapterHost entry is now integrated; see
[CHAPTER_GRAPHICS_RECOVERY.md](CHAPTER_GRAPHICS_RECOVERY.md). The results above
describe the earlier player-only verification run.


Q06 palette follow-up (2026-11-10): the original-shadow abort is resolved;
see [Q06_SKIN_WEIGHT_COUNT.md](Q06_SKIN_WEIGHT_COUNT.md). Historical and
cross-provider visual differences remain failed gates, separately from recovery.
