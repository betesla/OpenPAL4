# Static-wall isolation and matching SDK observation

Evidence root (2026-11-10):
`H:/PAL4/artifacts/librw-original-targets-20261107/collision-isolation-20261110`.

The previous [cave-route diagnostic](MAINLINE_CAVE_INPUT.md) found nonzero
requested movement changed to zero before an accepted floor stage. This round
isolates that correction without repeatedly rendering the opening.

## Reproduction and input provenance

The optional fifth argument of pal4_navigation_geometry_probe is a query-word
file. Every nonempty line contains exactly eleven decimal uint32 words:
upper sphere x/y/z/radius, lower sphere x/y/z/radius, then requested delta x/y/z.
The replay is bounded to 4096 inputs. Bad lengths, extra tokens and nonfinite
query values fail; an existing output directory is rejected without overwrite.

```text
pal4_navigation_geometry_probe GAMEDATA WORLD SCENE NEW_OUTPUT [QUERY_WORDS]
```

The helper reuses ArenaSource and SceneCollision. It registers original static
wall Atomics in the same contiguous source order as ChapterHost, runs all walls
together, then each Atomic separately. It writes original-wall.dff for the
independent SDK observation, plus wall-resolution.jsonl and the usual geometry
and complete source-read reports. These are diagnostic outputs; the runtime
does not consume them as assets or collision caches.

Six inputs come from cave-route frames 1500, 1590, 1591, 1685, 1800 and 2100.
Position and requested/final displacement words are actual captured values.
Sphere centers are **derived**, using the existing shared discrete PC24 height
sequence and portable controller radius 18, not sampled inside the original EXE.
query-provenance.json states this limit. Therefore this is controlled identical
input/library observation, not original-PC same-input whole-game acceptance.

All six all-wall outputs match the actual chapter's resolved displacement
words. Atomic 0 alone produces the same six results. This demonstrates that the
static wall suffices for this captured correction; it does not prove that other
objects are irrelevant at all positions or that the collider is wrong.

## SDK observation

The separate Win32 target pal4_wall_collision_sdk_oracle loads the exact original
wall DFF into the hash-pinned matching SDK, preserving its real Atomic/Frame/
geometry ownership and callback order. It calls unchanged shared
ConfigCompositeCollision::CheckThirdList; intersection and transformation/
normalization services call the actual public SDK. Unsupported dynamic-object
and floor services fail explicitly; they are not represented as successful
stubs. RegisterWallAtomic's fixed hard-block field is retained.

```text
pal4_wall_collision_sdk_oracle ORIGINAL_WALL_DFF QUERY_WORDS NEW_OUTPUT
```

The observer records each actual sphere/line query, hit triangle identities,
SDK local normal/vertex words, closest point/distance and final displacement.
Its hidden 800x600 window is constrained by native_test_display to the secondary
1600x900 monitor; it does not open audio or show/focus a game window. It does not
input/write/advance the preserved original process. Its PE imports contain no
original game DLL; this is an oracle dependency check, not shipping-game proof.

| Captured frame | Original chapter / static replay | SDK comparison |
| --- | --- | --- |
| 1500 | exact replay | displacement differs |
| 1590 | exact replay | displacement differs, including Y |
| 1591 | both zero | exact zero |
| 1685 | both zero | exact zero |
| 1800 | both zero | exact zero |
| 2100 | both zero | exact zero |

The four stopping outputs agree with the SDK. The earlier two wall corrections
still fail strict comparison. These results do not justify disabling a wall,
relaxing collision, changing the radius or claiming the route should pass.

A normalization-only experiment reused rw_math::Normalize in SceneCollision,
but still failed those two cases. Its outputs remain in math-normalize and
math-normalize-comparison.json; the production change was withdrawn. The final
restored replay matches the prior portable output completely. The detailed SDK
report also repeats exactly in an independent process, excluding no numeric data.

## Identity, checks and next boundary

The active IDA's complete 5FF3D0, 5FFCB0 and 5FFEB0 functions match canonical
PAL4.exe bytes (682/499/336 bytes). 5FFD25 and 5FFF78 call RwV3dNormalize.
See function-identity.json; this limited identity is not a blanket EXE or SDK
claim. The first wrapper attempt omitted the actual Atomic->Frame service and
failed before producing a complete report; that output is retained separately.

Linux replay and Win32 SDK oracle builds pass. The portable exporter/replay
sources pass Android ARM64 syntax. Three malformed-query rejections and the
no-overwrite check pass. No new Android runtime, whole-game side-by-side images,
APK/NRO, Switch hardware or Apple result is claimed here. UI is unchanged.

The old flattened sphere adapter has not become SDK-equivalent. The separate
[limited SPHERE proposal](../history/android/RenderWare移动球查询兼容方案_20261110.md)
states the required original-data boundary, exact acceptance cases and the
authorization gap: the previous BOX scope explicitly excludes sphere queries.
No new private sphere algorithm has been implemented while that confirmation
is pending.
