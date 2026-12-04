# Native actor skin callback batching

With `PAL4_NATIVE_ACTOR_SKIN_BATCH_EMPTY=1`, `NativeActorResource::RenderAtomic` passes the complete GL3 instance header to
`skinRenderCB` when the frozen Atomic appearance is empty. The callback already
sets up vertex input and uploads the current skin matrices once, then draws the
header's meshes in their original order. For nonempty appearance, the runtime
continues to submit one mesh at a time so visibility, material color, UV
transform, and geometry modulation remain scoped to each source draw.

The default is `0`, pending a meaningful Switch result. This is intentionally limited to empty callback results. It does not infer
material or bone state. The opt-in `PAL4_NATIVE_ACTOR_SKIN_TRACE=1` diagnostic
prints one line for each drawable Atomic that reaches the empty-appearance path
on its first render. The `atomic` index is original prepend-order index;
`callbacks` is the expected callback count for the selected compile-time path.
There is no trace output for Atomics that never render or return nonempty
appearance.

## Desktop Q01 A/B, 2026-11-11

The original Q01 resources and held3 camera/pose were run with the offscreen
GL3 probe and the chapter queue on Mesa D3D12 (RTX 4080 SUPER), O2 and no LTO.
Each mode reported 159 first-render empty-appearance Atomics and 160 meshes:
158 single-mesh and one two-mesh Atomic. The trace calculates the callback
counts from the selected path; it is not an independent callback counter.
Those calculated counts are 160 versus 159, with no zero-mesh records.

All six 800x600 raw RGBA pairs (three probe and three chapter frames) were
byte-identical; maximum and total absolute RGB differences were zero. The
chapter submission logs were byte-identical. Over 30 post-warmup probe frames,
median CPU submission was 2.280 ms baseline and 2.299 ms batched; GPU medians
were 0.32256 and 0.325632 ms. This sample does not establish a speedup or
Switch performance. Both chapter runs exited 1 after capture with `truncated
package header`, so the chapter contract as a whole did not pass.

The machine-readable report, raw frames, logs, unscaled image pairs, and
absolute RGB differences are in
`H:/PAL4/artifacts/skin-batch-ab-20261111/verification/`. The following WSL
command runs two executable directories built from the same source with
`PAL4_NATIVE_ACTOR_SKIN_BATCH_EMPTY=0` and `1`, respectively, and
`PAL4_NATIVE_ACTOR_SKIN_TRACE=1` in both. It requires numpy and Pillow and a
new output directory:

```sh
GALLIUM_DRIVER=d3d12 python3 tools/portable/librw_gl3_probe/verify_skin_batch_ab.py \
  --baseline /mnt/h/PAL4/objs/skin-batch-verification/baseline-bin \
  --batched /mnt/h/PAL4/objs/skin-batch-verification/baseline \
  --gamedata /mnt/i/Games/original/gamedata \
  --fixture /mnt/h/PAL4/artifacts/librw-gl3-complete-20261105/original-held3-pose.txt \
  --output /mnt/h/PAL4/artifacts/skin-batch-ab-20261111/new-verification
```

This is not original-EXE or full-game visual acceptance. For zero meshes the
trace reports zero batched callbacks even though the current fast path calls
the callback once; none occurred in this run.

## Switch A/B

Use two fresh build directories so CMake captures the source-local flags on
first configure. Build the same revision and source tree for each run, keeping
all other Switch options, the 0.3.11 save-90 entry point, scene, display mode,
and input sequence fixed.

```sh
export PAL4_SWITCH_BUILD_TYPE=RelWithDebInfo
export PAL4_SWITCH_JOBS=6
export PAL4_SWITCH_TARGET=pal4_test

PAL4_SWITCH_GAME_BUILD_DIR=/mnt/h/PAL4/objs/skin-callback-ab/baseline \
CXXFLAGS='-DPAL4_NATIVE_ACTOR_SKIN_BATCH_EMPTY=0 -DPAL4_NATIVE_ACTOR_SKIN_TRACE=1' \
  game/ports/switch/build-switch.sh

PAL4_SWITCH_GAME_BUILD_DIR=/mnt/h/PAL4/objs/skin-callback-ab/batched \
CXXFLAGS='-DPAL4_NATIVE_ACTOR_SKIN_BATCH_EMPTY=1 -DPAL4_NATIVE_ACTOR_SKIN_TRACE=1' \
  game/ports/switch/build-switch.sh
```

Capture stderr from each device run and compare the
`PAL4_NATIVE_ACTOR_SKIN` records. The `atomic` and
`meshes` fields must identify the same empty-appearance Atomics, while
`callbacks` changes from `meshes` to one. Any missing or additional Atomic is a
failed applicability check.

For image validation, capture the same raw framebuffer pair at the same
post-load frame on both builds. Report exact file hashes, dimensions/format,
changed-pixel count, and maximum/total absolute RGB channel difference; do not
use a screenshot viewer or resized image as the pixel comparison input. Record
the same interval's CPU/GPU timing separately. The trace is compile-time
optional and should be disabled for performance timing.
