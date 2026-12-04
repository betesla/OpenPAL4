# Shadow ground-projection adapter

2026-11-09. Portable ShadowProjection adapts the unchanged game
CameraCollisionRender::RenderWorld/RenderGeometry (5FE040/5FE270). It handles
neither world search nor animation. Query, public-library math and immediate
render submission are explicit borrowed services. No generated runtime asset,
Python runtime preprocessing, flattened world scan or substitute floor mesh is
introduced. The existing production shadow admission guard remains active.

## Reuse and boundaries

- pal4_portable_shadow_projection owns its actual 1,500 typed immediate vertices
  and count, plus call-local input/triangle views. Shared game code controls
  state sequence, normal/depth/UV clipping, +0.4 Y, packed shade, batch boundaries,
  transform rejection and triangle statistics. No second projection algorithm.
  Logical roles map only current typed data, never truncated pointers or dummy
  SDK camera allocations.
- Public headers use standard C++ and shared game data, with no GL, EGL, SDL,
  OS, SDK or librw types; their full preprocessing closure was checked.
- pal4_librw_shadow_projection_math uses public librw scale/translate, the
  previously approved inverse compatibility API and original-SSE point transform.
  No new private math rule is introduced.
- ShadowProjectionQuery must synchronously visit actual BOX/sector results in
  SDK order. No default query/success stub exists. Missing services reject;
  rendering/query errors poison the owner and prohibit replay. The sink borrows
  each batch synchronously. A real GPU sink with target/state restoration still
  needs composition before production activation.

Original Frame modelling starts at+16: Frame+48/+52/+56 reads matrix.at, not pos.
The first adapter incorrectly mapped these to position. The independent SDK
pointer oracle exposed different backface counts/vertices. Correcting the view
mapping restored exact output without modifying shared game source.

## Verification

Evidence: H:/PAL4/artifacts/librw-original-targets-20261107/shadow-projection-adapter-20261109/.

The Win32 SDK oracle uses real inverse/scale/translate/point APIs, x86 camera,
Frame and triangle pointer layouts, and unchanged shared game functions. The
portable test instead uses the new typed-view adapter and librw math. Both have
explicit diagnostic submission loggers, not GPU image consumers. The SDK window
is hidden, 800x600 on the secondary1600x900 display. Android helpers run separately
without restarting or advancing paused gameplay.

| Input | Cases | Batches | Transformed vertices | Result |
| --- | ---: | ---: | ---: | --- |
| Controlled normal/clip/scale/shear/mode/intensity/transform failure | 32 | 37 | 27,087 | SDK/Linux/Android byte exact |
| Original BSP matching-SDK callback record replay | 210 | 242 | 214,977 | SDK/Linux/Android byte exact |

Controlled cases cover full1,500/partial batches, normal-side/UV/depth rejection,
positive/negative/zero intensity, both shade modes, fog state restoration,
transform rejection, missing query and failure poisoning. The fixture's initially
guessed >30,000 coverage check was wrong; the SDK measured exactly37 batches and
27,087 vertices, now enforced as exact counts. Old failed sdk.txt/linux-final.txt
are retained as failures. Initial compilation also found upstream unused-header
warnings; third-party paths are now SYSTEM while module warnings remain errors.

World replay preserves all113,956 callbacks and their normal/vertex words/order
from the existing matching-SDK Q01/Q01, Q01/N01 and ZJM BOX oracle. The diagnostic
sdk-world-callbacks.bin is never runtime data. Projection cameras are controlled
orthonormal downward views derived from query boxes, not original game shadow
cameras. Empty queries are retained. Callback replay cannot prove BOX search.

cross-platform-verification.json records exact traces of2,100,795 and17,120,878
bytes. State calls, packed color and all nine immediate-vertex words compare
without normalization/tolerance. Three component producer commands each pass
Switch and NDK ARM64 syntax. This is standalone component configuration, not a
complete application link/device result. No application ELF/NRO/APK was built.
This numeric-only test creates no new screenshot comparison.

## Remaining production work

The earlier collision exception covered only ground line queries. On2026-11-09
the user separately approved the limited BOX extension recorded in
../ports/android/RenderWare阴影盒查询兼容方案_20261107.md. Current librw supplies neither
the required sector nor collision-tree BOX iterator. Do not implement a private
replacement outside the approved scope or activate shadows from callback replay
without complete SDK/original query validation.

Then bind actual world queries and complete GPU sink acceptance, compose
the actor shadow asset/mask owner into original chapter update/camera passes,
and preserve Engine/Frame checkpoints and borrower lifetimes. Verify original
query boxes, projection vertices/UV/color, GPU images, original same-frame
side-by-side and absolute RGB differences. Mask equality alone cannot close it.

Historical117 pixels, chapter1, Switch/ARM64 application devices and Apple hardware
remain open. UI migration stays with its other branch.

## GPU submission follow-up, 2026-11-09

`RenderDevice::renderShadowProjection` now supplies a guarded backend boundary.
The librw sink uses the existing default Im3D shader and the unchanged shared
game projection algorithm; it does not introduce another shader or BOX search.
It requires a current active frame, a device-owned opaque square mask, a
non-feedback target and a synchronous query. Output counters are published only
on success. Callback capture/frame transitions/nested projection reject. The
source/device leases survive synchronous callbacks. Query exceptions restore
texture/fog/shader state and leave the frame manageable; already drawn pixels
are not rolled back. No chapter caller is enabled.

`pal4_shadow_projection_gpu_contract NEW-directory` and the matching SDK target
`pal4_shadow_projection_gpu_sdk` render eight controlled 800x600 cases. The mask
is independently uploaded from identical CPU bytes; this isolates submission
and does not validate the complete actor-mask/BOX/chapter chain. Six cases
(positive/half/negative intensity, mode1, zero intensity and a two-batch stream)
are RGBA byte exact. Nonzero shadow cases change 4096 pixels. Both cases with
an additional solid Im3D plane fail strict image comparison by 64 RGB pixels:
the solid plane edges occupy rows268..331 in SDK and269..332 in librw. The
shadow itself uses the original Y+0.4 offset. This is an unresolved raster edge
boundary, not permission to shift geometry, align images or relax comparison.
The complete GPU gate remains **failed: 6/8 exact**.

The initial GL error1280 came from binding an unused stage with zero sampler
preferences. The sink now calls the existing public `setTextureRaster`, which
normalizes preferences before binding. Earlier failed runs are preserved.
The public portable header now forward-declares the game vertex type, keeping
game implementation includes out of unrelated render-device consumers.

Idle/missing-query/invalid-current-target rejection, unchanged failure counters,
query-exception state recovery and callback reentry tests pass on Linux. Their
eight images are byte-identical to the pre-guard-test run. Existing framebuffer
and eight-image effect GPU contracts pass. The32-case numeric trace still
matches the SDK trace exactly. Device, GPU sink and typed adapter pass Switch
syntax and NDK ARM64 syntax with actual producer flags. Android GPU execution,
Switch application/device and Apple hardware are not covered by these results.

Evidence: `H:/PAL4/artifacts/librw-original-targets-20261107/shadow-projection-gpu-20261109/`.
`comparison.json` preserves exact pixel/byte counts and bounds; every case has
an unscaled1600x600 side-by-side image and800x600 absolute RGB difference image.
The user has no Apple build/device environment; Apple validation is deferred.

Follow-up: Android ES3.0 GPU execution now completes after correcting the
test-only RGB mask upload. Strict default results are D3D12 6/8, llvmpipe3/8,
Android SwiftShader1/8 exact. A solid-only sweep reproduces the integer-edge
defect without shadow projection on all three portable providers. Sampling
isolation and a rejected highp experiment are documented in
[SHADOW_GPU_VALIDATION.md](SHADOW_GPU_VALIDATION.md). These findings supersede
the earlier statement that Android GPU execution had not been exercised; no
complete GPU acceptance or chapter shadow activation is claimed.

The actual actor-mask owner now supplies its own latest image and numeric
camera through shared `CameraRenderPass::Render`. Four original resource models
run on SDL/EGL/Android; see [SHADOW_GROUND_OWNER.md](SHADOW_GROUND_OWNER.md).
This closes an owner/consumer boundary, not world BOX search or chapter activation.


2026-11-09 后续真实 BOX 数值闭环通过：SDK 从真实 RpWorld 查询，Linux/Android 从原
CPK 查询，相同 210 输入经未改写共享 5FE040/5FE270 产生 242 批/214,977 顶点，
状态/顶点/UV/颜色报告逐字节相同，不再用记录的 hit 生成回调。32 受控回归通过。
这是数值 sink 验收，实际场景 GPU、章节启用和原版整帧继续开放。
见 [SHADOW_BOX_ORACLE.md](SHADOW_BOX_ORACLE.md)。
