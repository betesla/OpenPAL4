# Chapter player/NPC shadow camera phases

The default chapter now invokes the original player/NPC camera phases around
the main scene. GPU begin/clear precedes the optional pre-world phase; GPU end
and presentation remain after the post-scene phase and effects. The original
GameWorldFrameProcessor EndFrame operation denotes scene render-state clear,
not GPU presentation.

## Shared dispatch and actual data

The two camera regions are extracted from the existing shared519C50 processor.
Its complete PC dispatcher calls those same functions; the portable
RenderChapterShadows adapter supplies actual collection consumers and numeric
call-local roles. It does not install empty Pet/PalObject/skill services to
pretend the complete frame is connected.

The pre-world region reads the actual optional fog record, tests enabled byte1
and mode word8==3, and then visits players followed by NPCs. The post-scene
region always visits players followed by NPCs, after the scene tail queues and
scene render-state clear, before effects. Both callbacks and a nonzero camera
are required even when the prepass gate is false. Callback failure stops the
remaining phase. The shared complete processor preserves its failed-world
early return and remaining operation sequence.

ArenaSource::ReadOriginalFogConfig reads the original WORLD/SCENE/SCENE_fog
CPK member into memory and reuses FogConfig::Initialize/Load with a bounded
memory file. A missing optional record stays absent; a truncated present record
is an error. The renderer owns the actual numeric scene metadata and retains it
across supported scene-resource checkpoints. This adds no offline cache or
original Windows library dependency.

PlayerRoster visits actual active slots in shared441450 order. SceneNpcs now
retains its source-name index order using the original case-sensitive comparator,
reading each actual active flag at its turn. Both body and shadow collection
consumers use that order. The existing closest-NPC query also reuses the immutable
name order instead of rebuilding it on each query. GPU slot IDs remain source
indices; native addresses are never sorting keys. A proven absent shadow source
is skipped; a populated but unbound collection fails explicitly.

Each actual shadow owner consumes its existing canonical resource, previously
produced mask and actual destination BSP. Shadow settings use the existing
ordinary initialized values (enabled1, strength1, depth69, option0), confirmed
against the read-only live original. The host records completed phase counts,
active-player/NPC visits and actual projection work. Shadow disable/re-enable
changes projection without recreating gameplay owners.

The initial fog-enable-only boundary has been superseded by the shared original
fog policy and platform-free full device fog state. ApplySceneRenderState runs
after pre-world shadows; ClearSceneRenderState clears original enable/table/
vertex/range state before post-scene shadows/effects, without ending the GPU
frame. Mode/color/start/end/density are wired to public librw fragment fog.
This implements the ordinary policy; fog metadata matching, scheduling and
component image gates still do not establish original whole-frame shading parity.

## Evidence

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/chapter-shadow-passes-20261109`.

- Current IDB/input identities are recorded. All bytes of519C50 (251 bytes),
  667590 (132 bytes) and5FCA10 (211 bytes) match the canonical original EXE.
  The519C50 instructions prove both placements and the conditional gate.
- Original PID71872 was revalidated against the canonical reference EXE path.
  Read-only repeated memory observations supplied the current scene fog and
  shadow globals. No game input, frame credit, lazy getter or write was used.
  SDL and Android CPK loaders match all eight exported fog scalar words
  (presence, active, enabled, color, mode, start, end, density).
- The CPU test covers30 presence/enable/mode combinations, original collection
  order, actual camera identity, missing callbacks and exception short circuit.
  Existing complete GameWorldFrameProcessor tests and shared FogConfig tests pass.
- SDL/offscreen and Android/SwiftShader run actual original player resources in
  Q01, using its real enabled mode3 record, and a controlled mode3 input. Shared
  dispatch and direct original-order reference images are exactly equal. They
  retain original body/mask/pose/leader/resource-lifetime regressions.
- Both providers also run a populated original Q03/XN03 NPC shadow owner through
  the same phases, with actual BSP projection and exact reference/dispatch
  pixels. Its standalone player roster is genuinely empty, not an unbound game
  manager replaced by a default no-op.
- Actual original CSB new game reaches N01 dialogue. The host reports zero
  pre-world phases, one post-scene phase, one player and one NPC visit, and231
  projection vertices. Disable/re-enable and nonmutating unsupported checkpoint
  rejection pass. Supported actor-only restoration preserves fog metadata.
- All30 same-provider image comparisons are exact. Every comparison includes an
  unscaled side-by-side image and absolute RGB difference. The SDL/Android
  projected scene still differs at315,090 RGB pixels; that failed cross-provider
  gate is preserved without masking, tolerance, alignment or baseline replacement.
- Nine production/shared sources pass both Switch and Android ARM64 syntax
  checks with actual target flags. CPU-only public headers pass. No game APK,
  ELF or NRO is generated; tests remain silent/offscreen and do not take focus.

## Remaining scope

Strict original/cross-driver fog shading acceptance, special sector-shadow/fog mode, full player scene-entry
callbacks, actor instance bounds+524, remaining
Pet/PalObject/skill/related-animation frame services, active-shadow checkpoint
recreation and full original/cross-driver frame acceptance remain open. The
portable dispatcher reuses the verified ordinary camera path; it does not
silently select a substitute special path. First-chapter and hardware acceptance
are not claimed. UI stays outside this migration. Apple validation remains
deferred by the user.

The follow-up [scene fog investigation](SCENE_FOG_RENDER.md) records original
shader/CPK values, independent D3D9 references, generic fragment fog and the
shared scene-state integration. Its controlled API and actual-resource policy
gates are component evidence, not original whole-frame acceptance. Initial
driver-vertex and state/color failures are retained with corrected interpretations.

The extended original-CSB driver exposed a real N01→Q01 auxiliary-camera
synchronization failure beyond the first-dialogue smoke. Shadow mask rendering
now synchronizes its actual world's associations before the camera consumes
the global dirty Frame list. SDL/Android continue through tutorial10 to story
10201/player unlock, then the UI-free driver rejects its absent HUD binding.
See [full scope and receipts](AUXILIARY_CAMERA_WORLD_SYNC.md). First-chapter and
original whole-frame acceptance remain open.
