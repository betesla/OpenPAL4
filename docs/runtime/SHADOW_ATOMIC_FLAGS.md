# Shadow atomic flags and original hook names

The portable adapter reuses the existing reconstructed game functions
`ClumpManager::LoadClump/FindClump`, `TextFileScanner`, and
`CameraAtomicUserData::ClearUnmatchedFlags/SetUnmatchedFlags`.
Live original functions 0x5FCF80, 0x5FD040 and 0x5FAB70 match the canonical
`I:/Games/original/PAL4.exe` bytes. Evidence is in
`H:/PAL4/artifacts/librw-shadow-flags-20261107/live-byte-proof.json` and
`original-functions.json`. The IDB recorded launch.exe path currently contains
a different file; it is not the canonical executable.

## Resource and ownership

`ShadowHookNames` reads the original loose
`gamedata/Common/rpHookNameTable.hnt` through ordinary CRT file I/O and the
shared scanner. This is an original loose resource, not a generated cache.
It exposes a name-only view; it does not emulate the complete singleton or
its clump container. Unsupported operations reject. Successful loads append;
missing and empty inputs preserve old names. Matching is case-insensitive
prefix matching. The original file contains LeftHandWeapon and RightHandWeapon
aliases. File handles close on scanner exceptions.

Existing ObjectMemory stores logical records. Text uses standard containers;
text identities derive from the live record rather than allocating on every
lookup. A 1000-lookup test checks that live logical record count stays fixed.

## Actual data flow

`UpdateActorShadowFlags` maps the actual ActorRenderBindings atomic, geometry
and original user-data metadata to the shared callbacks. Pre-draw clears 0x60
(LIGHT/MODULATE) on unmatched geometry; post-draw sets 0x60. Post-draw is not
snapshot restoration. HNT matches retain their current flags. The original
string element index equals the user-data array index; tests include a numeric
array before a multi-element string array. Missing metadata rejects.

`ActorRenderer::SetGeometryFlags` validates the complete source geometry count
and only accepts LIGHT/MODULATE changes. Every GPU batch retains its original
source geometry index, including split/shared geometry. Vertex-layout changes
require rebuilding and reject before mutation. The CPU metadata and live GPU
batches are updated explicitly; an unused mirror cannot satisfy the contract.

## Verification and limits

The CPU contract is `pal4_librw_gl3_shadow_flags_cpu_contract`. The standard
runner includes it as shadow-flags-cpu, for 21 cases with the chapter baseline.
SDL and native EGL resource tests apply three actual pre/draw/post cycles to
four original CPK shadow actors. A separate lit triangle proves LIGHT and
MODULATE independently change GPU output, invalid updates leave output intact,
and resetting flags restores the original image.

This supplies callbacks and GPU capability, not production owner dispatch.
Original sunlight camera/light ownership, actual animation lifecycle, ground
projection and same-input original shadow/full-frame acceptance remain open.
Keep ActorResourceFrame's production shadow rejection until those are bound.
No UI migration, Switch application build or Apple runtime validation is claimed.
The shared scanner fgets result variable only addresses a fortified-CRT compiler
warning; the original ignored-return behavior is unchanged.

Current completed image checks: all 21 standard contracts pass; eight real-resource
SDL/EGL masks are exact, unchanged from the previous mask stage. Twelve independent
D3D9 texture-stage images are exact. Frozen Q01 production images remain byte-exact
to the preceding production baseline; actual original-PC RGB MAE remains
1.6097159722. Original-vs-current side-by-side and unregistered absolute RGB
difference images were generated and inspected. Existing foliage, ground and
character differences remain visible; this is not full original visual acceptance.
Android x86_64/ARM64 builds and Linux menu/new-game smoke pass. Runtime device
validation is separate. Final machine-readable evidence is
`H:/PAL4/artifacts/librw-shadow-flags-20261107/integration-audit.json`.
