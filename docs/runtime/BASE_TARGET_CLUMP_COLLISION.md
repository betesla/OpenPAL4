# Base-target Clump line collision

2026-11-09. The live resource line query now supports original geometries that
store multiple morph targets while the actual backend consumes target0. This
removes an overbroad rejection of real Q01 resources. It does not implement a
dynamic morph producer, target interpolation or the LocalFloat task runner.

## Original branch and ownership

The active IDA and canonical PAL4.exe agree on all 240 bytes of
`RpAtomicForAllIntersections` (7A7540) and all 1,490 bytes of
`MorphGeomForAllTriIntsecLine` (7A7650). Both are matched rpcollis library bodies,
not game reconstruction work. Their bytes and pseudocode are retained in
`clump-line-query-20261109/morph-functions-ida.json`; canonical matching and
hashes are in `morph-functions-canonical.json`.

For a line query the original selects its implementation by stored target
count, not by whether the current target is zero:

- One target uses the static geometry collision tree when present.
- Multiple targets use canonical triangle order and do not consult that tree.
  When the start/end vertex pointers are equal, the original uses those
  vertices directly. Otherwise it interpolates the selected targets first.

The existing approved collision compatibility adapter already has original
local vertices, canonical indices, the SDK triangle macro and the shared
GameWorldCollision nearest-hit logic. This change adds the explicit target0
admission mode and selects the original visitation branch; it does not add a
second interpolation or nearest-hit algorithm.

`OriginalClumpCollision` defaults to `single_target`. Callers must explicitly
select `base_target` to query a multi-target source. The actual librw resource
does so after checking native/original Atomic and morph-target counts. librw's
Atomic has no morph interpolator/producer in this backend: setGeometry and GL3
instancing consume target0. Original HAnim events animate Frames, not morph
targets. The public renderer still rejects legacy sampled-pose overrides.
Any future dynamic morph producer must supply its actual state and validate
that branch before use; this explicit mode is not permission to ignore it.

## Verification on original inputs

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/`.
`verified-morph-final/results.json` contains the final SDK/Linux/Android results.
The four additional DFFs were exported through the actual CPK and GameObjs.gob
readers using `--export-morph`; originals remain unchanged.

| Resource | Stored targets | Queries | Hits | Linux / SDK | Android / SDK |
| --- | ---: | ---: | ---: | --- | --- |
| Q01 floor | 1 | 1,200 | 314 | byte exact | byte exact |
| PALActor101 | 1 | 1,200 | 750 | byte exact | byte exact |
| title01 | 71 | 1,200 | 400 | byte exact | byte exact |
| entrance0 | 47 | 1,200 | 225 | byte exact | byte exact |
| item101 | 31 | 1,200 | 1,170 | byte exact | byte exact |
| tip01 | 47 | 1,200 | 616 | byte exact | byte exact |

Each record compares hit/miss, original triangle/Atomic, fraction bits and
world intersection coordinate bits. New inputs use all three line axes under
identity, translation and exact 90/180-degree root rotations; they are not
limited to downward rays that could miss upright signs. All four source models
have multiple targets and no collision-tree extension; this dataset does not
by itself prove the ignored-tree branch with a populated tree. The following
controlled SDK counterexample now covers that branch separately.

The SDK oracle independently checks loaded start/end target0 and value0 before
calling actual SDK intersections. Native Linux/Android tests also destroy and
restore each actual resource checkpoint and repeat a nonempty hit. Explicit
base-target mode works; the default unbound multi-target path still rejects.
Non-finite-inverse and source-less-cache rejection tests remain active. The
initial blanket generic-inverse rejection was superseded by the independently
verified finite-result adaptation described below.
The existing actual secondary-helper contract still runs on the two appropriate
single-target fixtures; upright multi-target resources are not falsely counted
as platform-helper lifecycle tests.

Read-only original process verification in
`original-base-target-revalidated.json` repeats the 19 prior multi-target Atomic
reads. Target endpoints, position and stored target counts remain exact. No
input, frame credit, hook, lazy getter or SDK call was sent to that process.
Android game PID 22788 was preserved while the separate pbuffer helpers ran.

`morph-final-audit.json` binds the final sources and Android binary to these
results and checks its ELF dependencies contain no Windows DLL. The CPU-only
public-header target passes. Six actual Switch production commands pass syntax
checks, without application output. Rebuilt `chapter-morph/` completes resource
cleanup; its five images remain byte exact to the preceding build and include
side-by-side/absolute RGB differences. The historical comparison still reports
environment0, actor117 and composition117 different pixels and returns failure.

## Populated-tree counterexample

`--export-tree-morph` is an SDK-only diagnostic mode. Starting from the original
Q01 floor, public SDK APIs remove/build collision data, add one unused target
and serialize four new Clumps to `tree-source-final/`. The original source file
is unchanged. These deliberately modified inputs are never used by the game or
packaged as resources. Tree bounds are moved to [100000,100001] on each axis,
which excludes all local test rays; the unused target's vertices are shifted
up100 while every loaded Atomic remains on target0.

| Controlled variant | Queries | SDK hits | Linux / SDK | Android / SDK |
| --- | ---: | ---: | --- | --- |
| Single target, no tree | 1,200 | 314 | byte exact | byte exact |
| Single target, valid SDK-built tree | 1,200 | 314 | byte exact | byte exact |
| Single target, excluding tree bounds | 1,200 | 0 | byte exact | byte exact |
| Multiple targets, same excluding tree | 1,200 | 314 | byte exact | byte exact |

The multi-target result is byte exact to the SDK's no-tree linear result, while
the same excluding tree suppresses every single-target hit. Thus using a tree
for the multi-target branch would fail this test. The zero-hit variant is an
intentional negative control: all three executables return1 with the explicit
empty-fixture error; the verifier requires this failure and compares every
miss record. It is not presented as a successful resource/lifecycle test.

Final results are in `verified-tree-cleanup/results.json`, generated by
`verify_tree_cleanup.py`. Normal and exception exits now release SDK Clumps
through RAII before engine teardown. Earlier filesystem-stream export failure
is retained; the final exporter uses the SDK's public memory stream and ordinary
host file output. Android game PID22788 is preserved throughout.

## Remaining integration gates

The LocalFloat producer still needs its real Machine task service, touch latch,
actor following and detach/graphics ownership. That service is not merely an
animation: the PC owner contains actual task containers, script/media/reward
services and state transitions. Enabling type2 without those endpoints would
silently change gameplay, so it stays rejected. The actor-following path also
requires the SDK MatrixQueryRotate axis/angle boundary. This is now available
through the approved isolated math module and actual root-resource query, with
SDK/Linux/Android byte-exact numeric and resource tests; see
[root rotation query](ROOT_ROTATION_QUERY.md). This covers only the consumed
axis/angle, not the SDK center API, and does not enable the LocalFloat task owner.

The original same-frame image gate, historical117-pixel actor/composition gate,
full chapter1, dynamic morph, Switch device and ARM64/Apple
validation remain open. UI is outside this migration; no NRO was built.
The initial direct librw generic-inverse failure has since been addressed by a
scoped public-library PC24 adaptation and actual scaled/sheared resource tests;
non-finite inverse results remain rejected. See
[matrix inverse fidelity](MATRIX_INVERSE_FIDELITY.md).
