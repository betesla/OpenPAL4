# Original root axis/angle query

2026-11-09. This is a limited addition to the user-authorized RenderWare math
compatibility boundary, not a private replacement for the full SDK matrix API.
`rw_math::QueryRotation` returns the axis and angle used by LocalFloat. It does
not implement, expose or claim equivalence for the SDK's center-of-rotation
output. The actual LocalFloat owner/task integration remains incomplete.

## Original boundary and implementation

Matched rwcore.lib routines at 765820 and 765A30 own the SDK query and its
degenerate-axis helper. Ownership remains `SKIP_RENDERWARE_PRIVATE_REWRITE`.
Read-only IDA captures of both bodies match canonical PAL4.exe bytes. The game
caller 59D280 queries the modelling matrix at Frame+0x10 and uses axis.y and
degrees; it does not use the computed center. Existing shared GobLocalFloat
game logic remains the consumer to integrate, rather than adding another
game-side yaw implementation.

The numeric adapter reuses the approved PC24 arithmetic, SDK-table Length and
Normalize functions. It retains the antisymmetric axis, trace subtraction,
normalization store boundaries, inclusive length<=0.01/trace<=0 degenerate
branch, strict largest-diagonal selection and original binary32 degree factor
0x42652ee1. The atan2 result remains double until the PC24 multiply/store;
narrowing it to float first would change the operation boundary. Host libm
atan2 has passed the datasets below; this is not proof for every possible
input or for an untested ARM/Apple libm implementation.

`ActorRenderer::QueryRootRotation` forwards through the device lease and actual
NativeActorResource. It reads the original Clump root modelling matrix, never
getLTM, the render-only skin root or a cached game Model mirror. The neutral
SceneObjectResource forwards it with its existing retired/prepared guards.
Unsupported backends reject explicitly. Resource queries reject nonfinite
input/axis/angle; the raw numeric function retains its outputs for comparison.
No native RenderWare or graphics object crosses the portable interface.

## Validation

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/rotation-query-20261109/`.

- `original-query-ida.json`, `canonical-proof.json` and
  `localfloat-caller-ida.json` retain instruction/byte evidence. SDK ownership
  derives from the existing matched archive manifest, not symbol names alone.
- `rotation_query_contract.cpp` calls only public RwMatrixQueryRotate in its SDK
  build. All four axis/degree words are compared raw, including signed zero.
  30,464 deterministic inputs cover five axis families, zero/tiny/negative
  angles, the 0.01 and 180-degree boundaries, 20,000 rotations, 10,000 bounded
  nonrotation matrices and 384 signed-zero/diagonal cases. SDK, Linux and Android
  x86_64 outputs are byte exact. Inputs/labels/golden/results are retained.
- Actual six original DFF resources (floor, actor, title01, entrance0, item101,
  tip01), 1,200 queries each, exercise uniform/nonuniform scale, reflection and
  shear. Root results are SDK/Linux/Android byte exact. Before each collision
  synchronizes LTMs, a full resource checkpoint before/after QueryRootRotation
  must compare exactly, including dirty lists and Frame/plugin state. All
  collision output bytes match the previously accepted scaled-inverse run.
  Destroy/restore/requery also checks exact root axis/angle words.
- Five actual Switch production compilation commands pass syntax-only checks.
  Five actual NDK producer commands pass with the target explicitly changed to
  ARM64. This is no ARM64 link/APK/device result. Android game PID22788 is
  preserved; probes run separately. No gameplay/scene reference is advanced.

Numeric tests do not render comparison screenshots. They neither replace nor
relax the historical 117-pixel actor/composition gate. Full original same-frame
image acceptance, chapter1, actual LocalFloat GOB/Machine/touch/follow/detach
ownership, dynamic morph, ARM64/Switch device and Apple runtime remain open.
UI is outside this migration. No application ELF/NRO was built.

The next [LocalFloat frame adapter](LOCAL_FLOAT_FRAME.md) reuses this query and
the shared game following function, retaining Matrix-only writes before the
original explicit Frame notification. Production Machine/actor ownership is
still a separate incomplete integration gate.
