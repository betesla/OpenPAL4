# Original actor mask on the real Q01 BSP

2026-11-09. The diagnostic now runs the existing `ActorShadowMask` owner,
`SceneWorldRenderer::QueryShadowGround`, unchanged shared game projection and
librw Im3D together on the original Q01 BSP. This closes the previously separate
controlled-ground fixture and actual-world query fixture at GPU submission.
It does not activate chapter shadows or establish original full-frame equality.

## Input and ownership evidence

Original PID71872 was revalidated live. A read-only snapshot captures actor101's
root, actual main/shadow cameras, dimensions/target sphere pointers, frustum box,
current C01 time and local-space HAnim matrices. Every dependency is read twice
and rechecked across the complete snapshot. No frame credit, input, capture
request, window operation, focus change or process restart is issued.

The maintained exporter is
`../ports/tools/original_observation/export_shadow_world_fixture.py`. It consumes the
existing actor/animation/main-camera identity metadata and writes63 numeric
fixture words, full read provenance and an optional diagnostic observed pose.
The exporter reproduces the initial snapshot files byte-for-byte. These are
validation fixtures, never packaged assets or runtime conversion caches.

`shadow_world_contract.cpp` opens original CPKs directly through `ArenaSource`.
It creates the real main actor, samples C01 using `SetOriginalPose`, borrows
those matrices for the original shadow DFF and gives the original root/sphere
inputs to its real light/camera owner. The ordinary shadow camera basis,
position, near/far/view-window words and BOX bounds all match the original
snapshot exactly. A separate run substitutes the observed matrices only as a
diagnostic: every pose word and all six images match the normal native-pose run.
Android/SDL/EGL pose words are also identical.

The world is the original render BSP; no floor-DFF, flattened scan, generated
ground plane or callback replay supplies receivers. All queries go through the
leased scene-world API inside its real active frame. Projection consumes the
owner's own latest32x32 filtered mask, and the mask is unchanged after drawing.

## Executed GPU cases

All captures use an explicit opaque RGB8 800x600 target, the observed original
main camera, original BSP materials and a silent offscreen/pbuffer context.
The fixture draws only the BSP world plus its projected shadow: environment
clumps, other actors, UI and complete chapter state are not composed here.
World ambient/culling and strengths are explicit fixture settings, not claimed
to be a complete original gameplay/render-state trace.

| Case | Setting | Queries | Triangles | Batches / vertices |
| --- | --- | ---: | ---: | ---: |
|0|disabled|0|0|0 /0|
|1|strength1|1|31|1 /93|
|2|strength0.5|1|31|1 /93|
|3|zero strength|0|0|0 /0|
|4|repeat strength1|1|31|1 /93|

Disabled/zero images equal the baseline exactly. Repeated active images equal
the first active image exactly. Strength1 changes1,463 pixels on SDL/EGL and
1,464 on Android; strength0.5 changes1,350 and1,347 respectively. This establishes
visible, repeatable consumption, not cross-provider equality.

- SDL/OpenGL versus native EGL/GLES on the same D3D12 provider: **6/6 RGBA exact**
  (five full frames and one mask).
- SDL versus Android SwiftShader: **0/6 exact**, retained as failed. The five
  frame RGB mismatch counts are348996,349063,349091,348996,349063; the mask differs
  at25 RGB pixels. Most frame differences already exist with shadows disabled.
  This localizes the remaining work beyond BOX/projection CPU data; it does not
  prove a particular driver/shader cause or authorize a tolerance.
- The strict comparator checks fixture, source-read provenance, camera and
  complete pose words, case ordering and query/projection counts before images.
  Mismatched camera/pose metadata and a missing case are rejected before output.
  Every image pair has an unscaled side-by-side and absolute RGB difference.

## Original EXE comparisons

The real last original shadow projection buffer is read-only at0x92F910, with
the original0x93CC04 statistic equal31. A one-case real-query fixture uses its
actual shadow Frame modelling matrix/flags3, view window and BOX. SDK, Linux
and Android each emit93 vertices; **all nine32-bit words of every vertex match
the retained original buffer**, including native-tail words without filtering.
Intensity1/mode0 are explicit inputs; original vertex colors are allFFFFFFFF.
The complete current original5FE040 body remains byte-identical to canonical
PAL4.exe (553 bytes, SHA03220863c5969babe1a91c98816b2f4fac6a0d7b9876ad7029a9adbb243b4ace).
This is original retained-buffer evidence, not a newly instrumented live call
trace proving every caller/global value or an entire gameplay sequence.

The existing original-mask probe also runs the actual observed root/camera/pose
without a seeded mask. All six RGB mask/downsample/filter stages equal saved
original capture `compare-original-draws-71872-3.json`. The real mask owner's
normal native-pose output equals its final stage byte-for-byte. The original
reference uses XRGB surfaces; this comparison claims the captured RGB channels,
not original undefined alpha. Prior historical bind-pose mask differences and
synthetic integer-edge/sampling failures remain separate unclosed records.

## Tools and remaining gates

Targets:

- SDL: `pal4_shadow_world_contract`
- native EGL: `pal4_librw_host_shadow_world_contract`
- Android EXCLUDE_FROM_ALL: `pal4_android_shadow_world_contract`

Arguments: `GAMEDATA ORIGINAL-fixture NEW-output [observed-hanim-matrices]`.
The optional pose override is diagnostic only; production/native runs use CPK
animation and actual actor producers. `compare_shadow_world.py REFERENCE
CANDIDATE NEW-output` performs the strict provider comparison.

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-world-gpu-20261109/`.
Final outputs are `sdl-verified`, `egl-verified`, `android-verified` and the
separate `sdl-observed-verified` counterfactual. `original-projection-vertex-comparison.json`
and `original-mask-comparison/comparison.json` preserve original comparisons.
The Android helper's ARM64 syntax check and dependency audit pass; its ELF
depends on standard Android/EGL/C++ libraries, not original Windows DLLs. This
is helper-only evidence. Previous Switch runtime-source syntax remains valid;
this round does not claim a new Switch build or device result.

Chapter GameResourceManager activation, complete original main-pass ordering
and same-frame image composition, special sector/fog rendering, Android raster
differences, historical117-pixel gate, chapter1 and Switch runtime remain open.
Apple validation is deferred per user instruction. No game ELF/NRO/APK or UI
migration is performed by these diagnostic targets.


The material sampler-precision hypothesis was tested separately from the earlier
Im3D experiment: adding `precision highp sampler2D` to the PAL4 material fragment
shader changes zero bytes in all five Android frames and its mask. The experiment
was rejected and the production shader restored; its source/captures remain in
`rejected-highp-sampler-pal4_pipeline.cpp`, `android-highp-sampler` and
`sdl-android-highp-sampler`. This does not identify the remaining raster cause.


2026-11-09 subsequent capability review: the current Android context genuinely
lacks S3TC/DXT, so its DDS fallback differs from the native-block desktop path.
A desktop forced-RGBA counterfactual reduces but does not eliminate full-frame
mismatches; dithering is excluded by an unchanged-output experiment. A public
rgbcx decoder evaluation fails the original85-texture corpus and is not adopted.
See [DDS fallback evidence](DDS_FALLBACK_COMPATIBILITY.md) and the separate
[resource/camera-pass ordering review](SHADOW_ACTIVATION_ORDER.md).


2026-11-09 resource integration update: the actual portable shadow owner now has
a canonical shared GameResourceManager adapter and an independent original-style
auxiliary camera. Enable/update/render/disable and rollback are exercised with
real CPK/BSP/GPU data. The main chapter dispatch and full-frame admission remain
open; see [resource binding](SHADOW_RESOURCE_BINDING.md) for evidence and limits.
