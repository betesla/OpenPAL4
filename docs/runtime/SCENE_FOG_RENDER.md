# Scene fog rendering investigation

Status2026-11-10: source/policy, standalone D3D9 reference and librw fragment fog
are implemented. The shared original policy is now wired into the default
chapter render path. SDL/EGL controlled gates pass; Android strict pixels fail.
Original whole-frame parity and complete chapter acceptance are **not accepted**.
No game ELF/NRO/APK is built by this investigation. UI stays outside this task.

## Original source and policy

`pal4_original_fog_source` reads original MatFX.cpk and scene fog directly through
the existing bounded CPK loader, exporting diagnostic evidence only. Production
must continue reading the CPK; these exports are not shipping cache assets.
`Shader\\ltMap.fx` is704 bytes: fixed-function vertex processing, ps_1_1
two-texture modulation, brightness0.3 and RGB saturation. Fog is absent from
the shader source; D3D9 applies fog after pixel processing.

Actual Q01 fog is active1, enabled1, color0xffffffff, mode3,
start2025, end34229, density0.0001. N01/L01 records in worldQ01 are absent.
Do not substitute historical estimated start/end values.

Apply51ACF0 (tail6630A0) and Clear51AD00 (tail663170) are re-read from the
active original IDB and checked against the canonical EXE. Shared
`GameWorldRenderState` remains the game policy: active/enabled gates;
table mode, vertex mode0, range fog0, ARGB color and independent start/end
or density; Clear resets enable/table/vertex/range. Main shadow scheduling
and fog metadata are described in [CHAPTER_SHADOW_PASSES.md](CHAPTER_SHADOW_PASSES.md).
Those completed gates do not establish fog shading parity.

## Controlled graphics evidence

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/scene-fog-render-20261109`.

`d3d9-explicit/` has108 hidden800×600 RGBA frames, samples.csv and API metadata.
`comparisons-explicit/` contains54 fixed-pixel/ps1.1 comparisons, explicit
controls, driver-vertex observations, unscaled pairs and absolute RGB differences.
All54 same-input pipeline pairs are byte-exact; disabled/none/half/full controls
pass. The ps1.1 probe outputs diffuse, not the original two-texture material;
this verifies post-pixel-stage fog behavior within that controlled input scope.

The driver-computed vertex LINEAR case equals table LINEAR in all tested pixels.
An earlier diagnostic incorrectly required those to differ and therefore failed:
`d3d9-controls/`, `comparisons/comparison.json`. The failure is preserved, and
the assumption is withdrawn, rather than changing a baseline or tolerance.
Explicit quantized vertex fog factors are an independent negative control:
435600 RGB pixels differ from table fog on the varying-depth quad. This is
not a claim that quantized specular alpha exactly models librw float varyings.

FOGTABLEMODE=NONE plus vertex-modeNONE consumes specular alpha as fog input:
alpha0 gives fog RGB(32,64,128), alpha128 gives(128,120,112), alpha255 gives
diffuse(224,176,96). FOGENABLE=false gives diffuse. A generic backend must not
silently equate tableNONE to FOGENABLE=false; original game callers and
supported-input policy still determine whether this mode is needed.

## Integration gates still open

Reuse shared GameWorldRenderState through a typed portable state adapter.
Keep API-specific constants and librw implementations below RenderDevice.
Independent fog start/end/density must not alter camera clipping. Preserve
legacy librw vertex-fog behavior when the explicit mode is not selected.

The generic librw extension updates UBO/non-UBO uniform layouts and raw
shader/generated .inc pairs together. Default/skin/Im3D share the simple
fragment shader; MatFX and PAL4 lightmap shaders use the same fog helper.
Actual draw validation currently covers Im3D/simple and PAL4 material paths;
complete skin/MatFX/shadow/sky interaction acceptance remains open.
ARGB must convert to librw's packed RGBA ordering. Perspective and orthographic
depth must be separately validated; sky, shadows and Im2D state need tests.

Retain exact D3D9/SDL/EGL/Android controlled captures and actual original-frame
comparisons as acceptance gates. Wiring verified shared game policy is an
implementation step, not a claim that a failing graphics gate passed. Preserve all pixel
differences; no masks, alignment, tolerances or replacement baselines.
The existing cross-provider projected-scene315090-pixel mismatch remains open.
Switch hardware and first-chapter acceptance are not claimed. Apple hardware
validation remains deferred by the user.

## Generic backend implementation and verification

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/scene-fog-backend-20261109`.
The directory began2026-11-09; final verification crossed into2026-11-10.

Public librw `FragmentFog`/setFragmentFog/getFragmentFog provide opt-in constant,
EXP, EXP2 and LINEAR fragment fog; default remains the legacy vertex path.
FOGENABLE and FOGCOLOR retain library ownership. Independent start/end/density
never change camera fogPlane or clipping. Invalid numeric/mode input is rejected
without changing actual remembered library state. Camera begin and external-draw
resume retain explicit fog settings. No new PAL4-only renderer is introduced.

The D3D9 parallel-projection oracle establishes that table modes use normalized
Z in that projection, rather than reconstructed eye distance. Fragment fog now
uses reciprocal fragment W for perspective and normalized fragment Z for
parallel projection. Both are tested with the same original Q01 parameters and
a nonwhite controlled color. The optional `parallel` argument selects this
second input set; it does not replace the original perspective reference.

The actual complete RenderBackend frame checkpoint now retains generic fog mode,
enabled state, RGBA color and exact start/end/density/factor bits. Backend
capture/mutate/restore/capture is exact, and a corrupt fog-mode checkpoint is
rejected without changing the real checkpoint. Upper layers store platform-free
numeric state; library enum/packing conversion remains in the librw adapter.
This does not enable the already unsupported active-shadow device-recovery path.

Final standalone tests run84 images per provider/projection: seven mode/control
cases, six depth geometries, simple and PAL4 material paths. SDL/offscreen and
EGL/surfaceless pass all336 D3D9 reference comparisons byte-for-byte across both
projections. All252 same-provider simple/material pairs pass across SDL/EGL/
Android. Every comparison retains an unscaled pair and absolute RGB difference.

Android/SwiftShader fails all168 full-frame oracle comparisons, with first
divergence at(0,0). The disabled1000 control differs at exactly800 top-row pixels:
reference diffuse(224,176,96), Android clear(1,2,3). Thus this raster-coverage
difference also exists without fog. Perspective EXP38000 additionally has
center green66 versus67, and varying-depth cases have further numeric pixel
differences. `android-first-divergence.json` records full row counts and samples;
no row is masked or excluded from acceptance. No factor quantization, color
substitution, geometric overscan or tolerance was added to manufacture a pass.

The existing four actual player resources, Q01 source/control shadow phases and
scene-transition ownership regressions pass, and all11 previous same-provider
RGBA images remain exact. This verifies preservation of those legacy consumers,
not acceptance of enabled fog on the full game frame.

Four affected production/library sources pass Android ARM64 and Switch syntax
with actual target flags. The dormant UBO branch initially exposed eight missing
uniform-name errors in pre-existing unguarded world/light/view/projection upload
calls. Guards now select cache-backed UBO publication; the branch passes ARM64
syntax. Initial failure evidence is retained. Its complete GPU activation is
unverified and remains disabled; tested production providers use non-UBO mode.
Shader .inc files are regenerated with the existing shaders/Makefile; there is
no new competing generator. The State layout is asserted as five vec4 bands.

No original game inputs, process-memory writes, UI migration, game packages or
commits are performed. Android helpers run independently of the paused app.
The next stage below wires typed shared game fog policy while preserving the
Android raster/depth/color failures and original whole-frame acceptance gate. Do not mark
the full renderer migration or first chapter complete from these component gates.

## Shared original policy and chapter wiring

Both the existing PC address-based consumer and portable numeric consumer now
call one implementation of GameWorldRenderState's active/device/enabled gates
and state order. The original memory consumer retains both mode reads and its
exact read/write trace. The numeric consumer uses actual FogConfigState data,
without fake addresses, world objects or device handles. Existing trace tests
plus60 paired numeric/address-based apply/clear cases pass.
The portable consumer imports world_fog_state.h only; the original memory/
GetD3DDevice interface stays in its separate PC adapter header. A CPU-only
transport test also covers missing/inactive records, one final publication
while crossing the previous range end, disabled-state preservation, unsupported
mode rejection and failed publication without a local commit.

The portable semantic sink starts from the real device's remembered fog state.
It applies the shared policy locally, validates the complete final state, then
publishes it without an intervening draw. This avoids rejecting a valid new
range whose intermediate start temporarily equals the previous end. Disabled
records only clear enable; active Clear sets enable/table/vertex/range to their
verified original values. ARGB→RGBA conversion belongs to this adapter.

RenderDevice now exposes platform-free sceneFogState/setSceneFogState. The old
enable-only boundary is removed after migrating its callers. RenderFogRuntimeState
is factored into render_fog.h, reused by the device and real frame checkpoint.
Invalid state requests leave the actual backend unchanged. Public-header tests
remain independent of native renderer headers.

DrawChapterSceneModels applies scene state after the original pre-world shadow
phase and before world/body drawing. It clears scene state after the scene tail
and before post-scene shadows/effects; exception cleanup uses the same Clear.
Scene FogConfigState still comes from original CPKs at runtime. This is shared
game policy integration, not an additional renderer or an offline cache path.

The independent [raster coverage investigation](RASTER_COVERAGE.md) retains the
Android failure and shows that neither blindly adding nor removing the current
half-pixel conversion matches the complete controlled input set on that driver.
No runtime provider-name workaround or new acceptance tolerance is added.

The real Q01 resource probe adds an independent direct-library reference for
the original mode3 state writes, using the actual original CPK fog record.
It checks GPU state before world drawing, keeps fog through body/scene drawing,
and checks that post-scene shadow/effect phases see fog disabled. Both SDL and
Android pass12 exact phase/stage image pairs and preserve all11 prior images.
Original CPK fog produces a visible difference at6 pixels on SDL and140 pixels
on Android for this specific near-camera input. These are effect observations,
not a claim of original/cross-driver whole-scene parity.

This test first exposed4 one-byte color differences between equivalent no-fog
frames. Initial hypothesis that returning a literal fog factor1 was enough was
disproved: `player-sdl`, `player-sdl-fixed` and `player-sdl-state-trace` retain
the failure. CPU/GPU state sampling showed CPU remembered white fog while the
initial GPU color was zero; after Clear it became white. Performing mix even
with fog disabled allowed the changed color to perturb rounding. The actual
fix bypasses color arithmetic entirely when fog is disabled and marks initial
fog color/enable for publication on engine reset. It does not substitute
fragment colors, bias geometry or compare with tolerance. Same-input pairs and
all11 legacy images then pass unchanged in `player-sdl-bypass` and
`player-android-final`. GPU white-color observations are separately checked by
the comparison tool, so image equality cannot hide a stale initial uniform.

The normal ChapterHost new-game path executes original CSBs and reaches the
first N01 dialogue with actual player/NPC/shadow owners. N01 has no fog record;
this is absent-config/ordinary-frame smoke evidence. The Q01 CPK probe is the
populated fog consumer evidence. This does not yet establish the full default
Q01 mainline path or the first-chapter endpoint.

Final audit caught two orthographic rerun commands missing their optional
`parallel` argument. Their perspective captures in `sdl-parallel-final` and
`egl-parallel-final` and failed comparisons are preserved. Correct inputs are
captured separately in `*-parallel-corrected`; compare_fragment_fog.py now
checks projection metadata and rejects unlike inputs before comparing pixels.
This is a test invocation correction, not a changed reference or render formula.

## Explicit regression inventory (2026-11-10)

The original fog fixture has11 legacy images; later complete player-resource
captures have31. The comparison tool keeps11 as its default and now accepts
`--expected-legacy-count 31` for that explicitly selected complete inventory.
It rejects a nonpositive count or a missing/extra baseline image before creating
the output directory. Every declared baseline image is still compared byte for
byte;12 phase pairs, GPU fog-color checks and visible fog-effect checks remain
required. Image sizes, tolerances and original-whole-frame status are unchanged.

Validated command shape (use a new output directory for each run):

```powershell
python tools/portable/librw_gl3_probe/compare_scene_fog_policy.py CAPTURE PRIOR_CAPTURE NEW_OUTPUT --expected-legacy-count 31
python -m unittest discover -s tools/portable/librw_gl3_probe -p test_raw_rgba_comparison.py -v
```

SDL and Android current resource captures each pass12 phase pairs and31 prior
images with the explicit inventory. Receipts and all unscaled1600x600 pairs/
absolute RGB differences are in
`H:/PAL4/artifacts/librw-original-targets-20261107/player-entry-restart-20261110/comparisons-sdl-inventory`
and `comparisons-android-inventory`. The earlier fixed-count failures are retained
in their original directories. These are same-provider regressions, not new
original-PC whole-frame acceptance.

Six focused evidence tests cover unsigned absolute RGB subtraction, exact
unscaled pair pixels, alpha-only drift, truncated frames, display-size limits,
missing baseline inventory and rejection of an empty declared inventory.

The backend now collects desktop GPU queries asynchronously; see
[GPU timing](ASYNC_GPU_TIMING.md). CPU/GPU timing is diagnostic evidence and
does not replace any image acceptance gate.
