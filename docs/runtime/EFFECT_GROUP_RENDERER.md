# Effect group rendering

`EffectGroupRenderer` owns one playback group's GPU resources and its pending
geometry commands. `Prepare` snapshots the current Dialog tree, culling,
dynamic vertices, transforms, render state and appearance. `Draw` submits the
prepared commands through the actual `EffectRenderer` and consumes the queue;
`ClearQueued` drops pending commands while preserving cached GPU resources.
The renderer, playback and backend must remain alive while commands are queued.

The chapter renderer uses this same owner for `DrawEffects` and preserves its
resource checkpoint through `Capture` and `Restore`. Combat should prepare
with the live combat camera and view-projection before the active frame, then
draw during the effect phase. The Combat game-object lifecycle binds the same
owner's `ClearQueued` to its EffectSystem registration. This queue is specific
to effects and is not the world or actor queue.

The original-resource GPU contract exercises queue clear, reprepare and draw
alongside `H_401_X01_1` playback. Its runtime result must be checked separately;
this owner alone does not establish the complete production Combat render flow.
