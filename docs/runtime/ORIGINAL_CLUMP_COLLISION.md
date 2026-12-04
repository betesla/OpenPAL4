# Live original Clump line queries

2026-11-09. This is a prerequisite for the LocalFloat movement helper, not an
implementation or acceptance of that helper's lifecycle.

## Ownership and boundary

`OriginalClumpCollision` retains immutable local vertices, canonical triangle
indices, the original collision tree and original prepend Atomic order from CPK
DFF bytes. `ReadDffObjectCollision(bytes, true)` explicitly requests this data;
existing flattened object/event consumers retain their previous default memory
cost. The additional retained vertex/triangle data has a 256 MiB input budget.

`NativeActorResource::IntersectLine` lazily creates the owner and reads each
Atomic's actual original Frame LTM and flags at query time. It does not use the
render-only skin frame rewiring. The neutral ActorRenderer and SceneObjectResource
interfaces forward through their current-context leases; retired/prepared owners
and legacy sampled-pose resources reject queries. No platform rendering type is
exposed by these interfaces. No Windows DLL is loaded by the portable runtime.

Nearest-hit selection, tie handling, Atomic identity and world-space interpolation
reuse `GameWorldCollision::ProcessClump`, `OnAtomic`, and
`OnAtomicIntersection`. The adapter uses the already approved isolated math/tree
compatibility modules and the unchanged public SDK triangle macro. It does not
introduce another nearest-hit algorithm. No visibility/COLLISIONTEST flag filter
or 8452 admission is implicitly added: the actual movement-helper caller must
apply its separate admission rules.

Supported input is original single-morph geometry, or stored multi-target
geometry with an explicitly bound actual target0 consumer, and the verified
identity/orthonormal and finite-result generic inverse branches. The multi-target branch uses canonical
triangle visitation rather than the static tree. Dynamic morph interpolation,
non-finite inverse results, non-finite/non-affine inputs and source-less flattened
caches remain unsupported. See [target0 evidence](BASE_TARGET_CLUMP_COLLISION.md).
The initial generic-inverse rejection led to a dedicated counterexample corpus
and a verified public-library PC24 adaptation; see [inverse fidelity](MATRIX_INVERSE_FIDELITY.md).

## Independent verification

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/`.
The final opt-in build results are in `verified-opt-in/results.json`.
The later target0 extension reruns these inputs plus four actual multi-target
models (7,200 queries) in `verified-morph-final/results.json`; the original two
datasets remain byte identical. Earlier sections below retain their test scope.

The SDK executable calls actual `RpAtomicForAllIntersections`; Linux GL3 and
Android ES3 executables use actual librw resources through the public resource
query. The SDK uses original PC24 floating precision and the same existing game
selection callbacks. Inputs are actual Q01 floor and PALActor101 DFF bytes read
through the CPK reader. Each has 1,200 deterministic vertical rays across four
root conditions: identity, translation, exact 90-degree rotation and exact
180-degree rotation plus translation.

| Resource | Queries | Hits | Linux / SDK | Android / SDK |
| --- | ---: | ---: | --- | --- |
| Q01 floor | 1,200 | 314 | byte exact | byte exact |
| PALActor101 | 1,200 | 750 | byte exact | byte exact |

Each record includes hit/miss, triangle index, Atomic index, fraction bits and
three world intersection coordinate words. Both portable tests also destroy and
recreate the resource, restore its checkpoint and repeat a known nonempty hit;
the initial general-inverse and source-less cache rejection checks passed.
The current inverse gate is the finite-result adaptation described above. Android ran
as a separate pbuffer helper; game PID 22788 was preserved, without new input,
APK installation or game restart. This is an x86_64 emulator result, not ARM64
phone or Switch runtime acceptance.

`game-functions-canonical.json` verifies all five queried IDA function bodies
against canonical PAL4.exe (SHA256
`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`).
The IDA input EXE itself differs; the exact compared bodies match.

### Retained matrix-flag counterexample

The first actor run had 22/1,200 fraction/point differences, with matching
Atomic and triangle identity. Numeric LTM words were equal, but the SDK fixture
left its root matrix flags at generic zero after `RwMatrixUpdate`; the production
numeric-root path uses verified orthonormal flags. Thus the engines took different
inverse branches. The final SDK fixture calls public `RwMatrixOptimize` before
FrameTransform to establish the same optimized-root condition independently;
all 1,200 actor records then match. Earlier failed binaries, difference report
and query76 diagnostics are retained. That initial result did not validate a
generic inverse; the later independent adaptation is documented above. Neither
result permits inferring flags from arbitrary numeric matrices during a query.

## Regression and remaining gates

Six actual Switch production compilation commands pass `-fsyntax-only`; no ELF
or NRO was requested or generated. The public renderer header test passes.
The rebuilt shared ChapterHost resource/cleanup contracts pass. Its five current
images are byte exact to the previous world-UV build, with side-by-side and
absolute RGB difference images in `chapter/`. Against the historical reference,
environment remains exact while actor/composition still differ by 117 pixels;
the chapter executable therefore returns failure as before. No gate was relaxed.

The portable GOB movement dispatcher still rejects LocalFloat/type2. The next
component now supplies the shared helper collection and SceneMovement consumer;
see [secondary helper checks](MOVEMENT_SECONDARY_HELPERS.md). This does not yet
register any production LocalFloat GOB or enable its following behavior.
`GobLocalFloat::AttachMovementAdapter` / owner+0x2cc and native
`AttachMovementHelper` identify the real PalMovementSecondaryChild producer.
Registration, threshold/Enter/Leave, live query consumption, actor following,
adapter selection and detach ownership must be integrated together. Monster Grid
obstacles and arbitrary NPC admission are not substitutes. Full original frame,
first-chapter and hardware validation remain open. UI is outside this migration;
Apple build/runtime validation is deferred until hardware is available.
