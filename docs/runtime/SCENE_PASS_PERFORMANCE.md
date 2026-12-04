# Switch scene-pass CPU profiling

## Baseline

Existing matching Q01 dialogue-25 captures show the scene tail as a large
unresolved CPU stage. In
`H:/PAL4/artifacts/switch-librw-test-20261110/profile-033.log`, the 77-frame
capture has CPU p50 66.685 ms and p95 76.249 ms. `scene.pass` averages 15.482
ms per frame (maximum 21.220 ms), between character submission (2.108 ms) and
post-scene effects (0.717 ms). The same-caption 0.3.2 capture in
`profile-032-dialog25.log` predates scene-pass substage labels, so its 53.510 ms
CPU p50 cannot identify which tail component changed. These are diagnostics,
not a controlled optimization result.

## Pass contract

`GameWorldScenePass::Process` retains the original order: secondary clump
(sky), arena sequence cache/render, primary clump (water), then geometry sort
callbacks for primary, geometry, and environment queues. The portable adapter
continues invoking the same resource callbacks and
`OriginalGeometryQueueOrder`; no queue is skipped, reordered, or replaced.

The adapter now adds nested `profile::Scope` labels under `scene.pass`:

- `scene.pass.sky`
- `scene.pass.sequence`
- `scene.pass.water`
- `scene.pass.primary_queue`
- `scene.pass.geometry_queue`
- `scene.pass.environment_queue`

The already-existing `chapter_scene_pass_tests` asserts the exact callback and
per-queue order, including failure behavior. A new trace should compare these
six child scopes against the same Q01 dialogue-25 range before selecting an
optimization. If one queue dominates, inspect its measured entry count and
`OriginalGeometryQueueOrder` cost next. If sequence dominates, separate
sequence resource count/render cost from the shared cache call. Do not remove
sky/water resources or change pass order to reduce the number.

No tests or builds were run for this instrumentation-only change. It has no
device acceptance; root will collect the next Switch trace after integration.
