# Monster graphics adapter

`MonsterSceneGraphics` borrows `SceneMonsterInstances` and `DistanceOptimization`.
Both must outlive it. It owns per-instance GPU meshes and atomic-distance/material
state, uses the instance's existing `ActorPlayback`, and never advances clocks.
The original scene render dispatcher must request each draw; this adapter does
not infer visibility, attach actors to a world, choose actions, or replace AI.

Current librw lifecycle:

1. Construct CPU state after original models exist.
2. Prepare `MonsterRenderResources` before initial animation selection; adopt
   those resources exactly once with `Upload(backend, prepared)`. CPU-only
   producers can use `Upload(backend)`; native producers reject that fresh-upload
   path because it would discard their real interpolator history.
3. `Draw(handle, projection, camera, options)` reads the current playback and
   transform, evaluates existing `AtomicDistanceInstance`, and passes the
   caller's actual frame queue/observer to the existing `ActorRenderer`.
   Generation is validated before indexing GPU storage. Native producers do not
   use draw-time palette overrides. The chapter shares its geometry queue with
   players/NPCs; it flushes through `DrawScenePass`, never inside the monster phase.
4. Before normal teardown, `Release()` with the owning context current. Before
   destroying instances/distance state, destroy this adapter.
5. A planned device handoff uses Capture/Retire/Restore. After actual context
   loss notify the backend before `Abandon()`. Native producers freeze/detach;
   a fresh `Upload()` is not a replacement for saved-state recovery.
6. Script scene re-entry reuses the existing `ActorRenderer` and
   `AtomicDistanceInstance`. `Register(handle)` restores the scene draw
   dispatcher only; it does not insert an Atomic or Clump into `RpWorld`.
   `AtomicDistanceInstance::RegisterClump()` replays shared 8450 processing
   after `ResetClump()`. Repeated processing is idempotent and preserves the
   original per-handle renderer, distance owner and collision geometry.

For the shared `GameArenaScriptCharacterCallbacks::Enter` path,
`MonsterSceneLifecycle` registers or syncs the retained DFF collision shapes at
`SetClumpProperties`, restores animation restart state, and initializes the
owned `MonsterBaseMotion` CollisionActor at the property callback. Existing
render geometry is prepared by `ActorRenderer` and consumed through the normal
draw pass. The monster resource has no embedded shadow camera (`words[12]` and
`words[13]` are zero), so `RenderCamera` returns through its shared zero-resource
branch; nonzero shadow or attached-effect owners remain unsupported. `Virtual72`
forwards the actual value of `manager+0x0c`. Re-entry rollback resets only
registrations acquired by that attempt.

The root task is rerunning the original M01 re-entry route and focused checks.
These code paths have no accepted test result yet. The M01 composition fixture's
mode word is zero, but it does not prove the corresponding value in an original
runtime scene. Neither that fixture nor draw registration proves `RpWorld`
sector membership.

The separate legacy GLES `Upload()` remains for existing diagnostic contracts.
It explicitly rejects backend queue/observer options rather than silently
ignoring the chapter's deferred submissions.

ChapterHost owns the adapter and uploads after the existing gameplay gate commits
a scene. Stop/replacement/failure retire graphics before the monster runtime.
Android surface recreation and Session destruction abandon old graphics names.
There is deliberately no unconditional monster loop in either platform renderer:
the shared monster render dispatcher supplies activity/frustum/draw ordering.
Populated gameplay ownership and world-sector membership remain separate gates.

Validation executables:

- `pal4_portable_monster_scene_runtime_composition_tests
  --original-gamedata <dir>`: M01 all-or-nothing group publication, four partial
  construction failure types, transform/grid cleanup, retry and close ordering.
  External callback side effects and consumed identifier values are not rolled back.
- `pal4_chapter_host_monster_scene_integration_tests`: empty-scene graphics owner
  lifecycle without GPU allocations; original-data mode retains the populated gate.
- `pal4_portable_monster_scene_graphics_tests <dir> <capture-dir>`: Android EGL
  pbuffer, 800x600, original M01/1 and M02/1, 20 instances/5 model occurrences,
  explicit Z01 at 0.125 seconds, local-origin fixture. Checks visible pixels,
  emitted triangles, unchanged clocks, current transforms, stale generation,
  release/reupload and actual context recreation with exact same-device pixels.

The model fixture disables distance optimization explicitly to observe all models.
It is not a real scene frame, PC visual oracle, active-world membership proof,
combat test, or authorization to remove the populated-scene gate. User-facing
screenshots and limits: `../ports/android/怪物绘制移植验证_20261030.md`.

2026-11-08: the formal librw path now prepares one native animation resource per
instance before the first Select, then adopts it into MonsterSceneGraphics.
Native producers no longer use draw-time palette overrides. CPU-only/GLES upload
remains for its active contracts; native recovery requires its saved state rather
than a fresh upload. Current ownership, SDK comparison, device scope and open
gates are in [MONSTER_NATIVE_ANIMATION.md](MONSTER_NATIVE_ANIMATION.md).

2026-11-08: actual shared geometry queue forwarding, original EXE byte evidence,
red/green test and pending-command retirement validation are documented in
[MONSTER_GEOMETRY_QUEUE.md](MONSTER_GEOMETRY_QUEUE.md).

2026-11-10 根任务复验：原始 M01／1 资源的 librw hide／show、实际碰撞／绘制恢复、
动画和精确 restart 回滚已在 Linux 离屏通过，见
`H:/PAL4/artifacts/switch-librw-test-20261110/reentry-linux3.log`。同一受控迷宫续跑
越过1889到 func2002 instruction1958（未绑定服务128），5043次绘制，显隐回归通过。
此新增结果尚未在 Android／Switch 验收，不代表已触发战斗。
