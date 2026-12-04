# Scene resource prepare and commit

`ChapterSceneRenderer::ResumeSceneGraphicsWithShadows` coordinates the actual
SceneObjects, SceneNpcs and canonical PlayerActions resource domains. It reuses
the existing original-CPK factories and portable render interfaces. No new game
algorithm or Windows DLL dependency is introduced; UI remains outside scope.

## Ordering

The caller captures the complete chapter state before retirement, suspends the
actual CPU resource owners, retires the old device, and recreates the resource
domain with RestoreResourceRuntimeState. The coordinator then:

1. Prepares object candidates without rebinding their actual playbacks.
2. Prepares NPC main/shadow candidates against the same restored world.
3. Prepares canonical player main/shadow candidates, retaining original storage.
4. Revalidates all three plans after all factories have returned.
5. Validates/restores the complete Frame/camera/shadow/dirty-root domain.
6. Commits the three prepared CPU domains with no intervening callbacks,
   allocations, animation selection, scene-entry replay or native synchronization.

Until step6 all CPU domains stay frozen. Failure in any preparation or in the
Frame layer unwinds every candidate while retaining the retired CPU checkpoints.
The renderer resource domain and imported world membership remain available for
retry. The final Frame layer keeps its own transactional validation contract.

## Object lifetime

SceneObjectGraphicsResume now provides the same exclusive-plan lifetime as NPC
and player plans. Validation checks collection shape, actual native checkpoint,
model bits, unique resource identities/world entries and detachable producers.
Preparation retains the graphics transition lease. Cancellation releases candidate
consumers/resources before releasing that lease, without thawing the source.
SceneObjects destruction cancels a live plan before movement/sound/object teardown;
a surviving external plan safely rejects Validate/Commit. Public Commit validates
again and rejects repeat commits. Existing SceneObjects::ResumeGraphics delegates
to this single implementation; its previous duplicate preparation path was removed.

The player future-consumer factory is shared between player-only and complete
scene recovery, so those paths retain the same canonical-owner requirements.
Public headers contain portable types only.

## Verification scope

Evidence root:
H:/PAL4/artifacts/librw-original-targets-20261107/scene-frame-transaction-20261110/.
Final execution/source/binary identity is recorded in final-audit.json.

The scene-recovery diagnostic enters first dialogue through actual original CSB
and media completion tokens. Per provider it performs two successful new-Engine
cycles and a third cycle destroying the actual SceneObjects source while object,
NPC and player plans exist. EGL/Android replace native contexts too. It injects a
second-object factory failure, rejects reentry and producer updates in callbacks,
cancels plans and injects an invalid shadow dirty root at the late Frame stage.
CPU reports and global native Frame state must equal the pre-preparation state
after that rejection; all producers remain frozen/detached. Successful restoration
checks actual CPU/playback/canonical identities, main/shadow/mask state, complete
Frame inventory and full scene RGBA. All image pairs include original-size
side-by-side and absolute RGB differences, without masking/alignment/tolerance.

Additional regression uses the existing original-Q01/H077 resource fixture and
Action/Machine tasks to exercise public object Commit and repeat rejection during
three Engine replacements. Player-only and legacy automatic-recovery guards stay
covered. These are lifecycle contracts, not original-EXE whole-frame acceptance.

## Remaining boundary

The active canonical-player ChapterHost entry now coordinates optional monster
candidates/external Frames, world-UV reconstruction, target creation, host freeze
and wall-clock adjustment. See [CHAPTER_GRAPHICS_RECOVERY.md](CHAPTER_GRAPHICS_RECOVERY.md)
for the current implementation and final verification. The explicit lower-level
coordinator still requires its caller to freeze the surrounding host. The first-scene test has actual NPCs but no NPC
shadow assets; combined simultaneous NPC/player shadow recovery in a populated
later scene remains a further gate. Previous NPC M01 shadow-only validation does
not substitute for that combined case.

Cross-provider image differences, original whole-frame acceptance, Q06 whole-frame/gameplay,
first chapter, Switch hardware and Apple remain open. No game APK/NRO build,
UI migration, reference-process input/restart/memory write or commit is included.

## Final execution (2026-11-10)

SDL/EGL/Android each passed two successful coordinated recoveries and a third
prepared-object-source destruction cycle. All domains stayed frozen on late
Frame failure; CPU reports and complete native Frame state rolled back exactly.
Twelve scene/mask image pairs were RGBA-exact. Player-only regression added four
exact pairs, and the original-Q01/H077 fixture with ordinary, Machine task and
initial auto-touch variants added nine exact uninterrupted/restored frame pairs.
Total25/25 mandatory pairs passed; all have unscaled pair and absolute RGB diff
PNGs. Additional cross-provider scene pairs remain0/4 exact and are retained FAIL.

Seven regression executables/cases passed, including public object Commit and
repeat rejection, original-CSB automatic-recovery guard and CPU-only headers.
Android ARM64 production/diagnostic three-source syntax and actual Switch devkit
two-production-source syntax passed. No game APK/NRO was built or installed.


Q06 palette follow-up (2026-11-10): the original-shadow abort is resolved;
see [Q06_SKIN_WEIGHT_COUNT.md](Q06_SKIN_WEIGHT_COUNT.md). Historical and
cross-provider visual differences remain failed gates, separately from recovery.
