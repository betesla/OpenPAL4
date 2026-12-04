# Owned mask to ordinary ground projection

2026-11-09. `ActorShadowMask::ProjectGround` now consumes its own successfully
rendered mask and the same private shadow camera. It calls
`ShadowCamera::ProjectGround`, which adapts unchanged shared
`CameraRenderPass::Render` (5FCA10). This closes the previously separate mask
producer and ordinary ground submission consumer at the actual resource owner.
It does not activate chapter shadows or supply a world BOX implementation.

## Game and backend boundary

`ShadowGroundSettings` carries the ordinary render-enabled, strength, frustum
scale and mode fields. Shared game code determines UpdateFrustum and the
disabled/zero-strength branches. The adapter passes the actual shadow Frame
modelling matrix and flags, view window and original maximum/minimum bounds
to `RenderDevice::renderShadowProjection`. It does not use the main camera or
reconstruct a frame from a pose with guessed flags. The existing librw sink
then consumes shared `CameraCollisionRender::RenderWorld/RenderGeometry` and
the existing library Im3D shader.

Call-local role values map real camera/mask/world services; they are not SDK
allocations or truncated pointers. The synchronous world caller supplies the
query closure. The ordinary adapter throws if it reaches a special sector/fog
stage. No empty/default query provider, linear triangle scan, callback replay
asset or private BOX algorithm was added by this owner integration. The user
subsequently approved the bounded BOX extension on2026-11-09; its implementation
and SDK/original query validation now pass their separate gates; see
[BOX evidence](SHADOW_BOX_ORACLE.md).

The owner must have a valid image and remain alive throughout the query. It
rejects image access and nested projection while busy. A failed projection
poisons the owner, invalidates image access and rejects retry, even if the mask
texture itself is unchanged. Device-level state restoration still permits
ending the current frame; drawn pixels are not rolled back. Backend/camera/
texture interfaces retain real engine leases. Upper portable headers import no
graphics API, SDK, OS, SDL or librw declarations.

Ownership manifests report individual review required at5FCA10/5FCC50. The
review used live IDA callers/global dispatch and existing shared game source;
these are game render policy, not a new private library implementation. Five
complete live-IDA bodies (5FCA10,5FCC50,5FCAF0,5FE040,5FE270) match the canonical
PAL4.exe bytes. `function-identity.json` retains sizes/hashes and the canonical
EXE identity. Shared game sources were not modified by this integration.

## Real-resource tests

The existing SDL and native EGL shadow-resource targets now exercise the
owned ground consumer. Android adds EXCLUDE_FROM_ALL diagnostic target
`pal4_android_shadow_ground_resource_contract`, using the same native EGL
fixture. It does not restart or send input to the running game.

All three run original CPK actors101,103,106,105 with their actual shadow DFF,
borrowed main skeleton pose, original HNT, directional light and64/32-pixel
mask/filter surfaces. Each model runs six ground cases: strength1,0.5,-0.5,
mode1, disabled and zero strength. The sixteen active cases execute one query,
two triangles, six vertices and one batch apiece, and change nonempty pixels.
The eight disabled/zero-strength cases produce no query/draw. The controlled
two-triangle visitor is diagnostic geometry, not a production world search.
Query boxes are checked word-for-word against the existing independently
SDK-validated camera helper path. Source masks remain unchanged after drawing.
These resource cases use bind pose and an identity actor root; animated/moving
actors and live chapter light/activation timing are not covered by this result.

Every model also exercises callback image/nested-call rejection and a thrown
world query followed by poisoned-owner image/retry rejection. Existing mask
allocation rollback and active-frame failure cases continue to pass. EGL and
Android independently replace the native context, reject lost-context access,
retire old owners/engine leases, preserve a replacement-context texture, and
successfully recreate the backend.

Original desktop and emulator PALActor.cpk SHA256 are equal. The emulator lacked
the original loose61-byte Common/rpHookNameTable.hnt; it was copied from the
original game directory and read back byte exact. This is an original loose
asset, not an offline-generated cache, APK payload or alternative resource
decoder. `source-report.json` records only original palactor.cpk member reads.

## Strict image results and fixture corrections

All providers use the same opaque RGB8 main target,800x600. SDL versus EGL is
**24/24 RGBA byte exact**. SDL versus Android is **8/24 exact**; the sixteen
active images retain RGB differences and are not accepted as equal. Original
SDK/EXE complete ground-image acceptance remains open. Earlier synthetic SDK
pixel gates also remain unchanged and failed where previously reported.

The32 saved SDL mask images from2026-11-07 also differ from current output.
Their camera/light snapshot files and source-read reports still match, but the
historical source manifest has changed. A same-binary `--mask-only` diagnostic
disables all newly added ground calls: all32 current masks remain byte exact
with versus without those calls. This excludes an observable change from those
calls; it does not close the historical rendering difference or establish a
new accepted baseline. Historical pairs/differences and changed-source hashes
are retained in `historical-mask-audit.json`.

The initial native-window comparison had24/24 equal RGB images but only8/24
equal RGBA images: SDL had an opaque default target, EGL had an alpha-bearing
pbuffer. It remains recorded as failed. Matching the actual RGB8 target format
fixes test inputs; no alpha bytes are ignored or overwritten in comparison.

The first Android integrated test also failed later mask equality by20 pixels,
maximum channel delta1. The new ground fixture had left its explicit fog/cull
state and main camera in place. Restoring those fixture-owned settings fixed
that regression without changing any production shader/filter or assertion.
Failed runs, mask pairs and absolute differences are preserved. This is a
fixture state-leak correction, not evidence of a production fog repair.

`raw_rgba_comparison.py` is shared by both GPU fixture comparators. Each case
gets an unscaled1600x600 side-by-side and800x600 absolute RGB difference;
alpha-only mismatches still fail. Source provenance and draw counters must
match before accepting corresponding cases. No alignment/mask/tolerance is used.

## Boundaries and evidence

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-ground-owner-20261109/`.
Final captures are sdl-rgb,egl-rgb,android-rgb. Failed earlier runs are retained.
Switch and NDK ARM64 syntax cover the actual camera adapter, mask owner and
shared game dispatch producers; neither is a full device/application result.
Real BOX traversal now passes the separate [BOX contract](SHADOW_BOX_ORACLE.md),
including the actual scene-owner query boundary. This ground fixture still uses
controlled triangles; it does not claim the combined real-world projection gate.
Combined real-world GPU projection now runs in the separate
[actual BSP contract](SHADOW_WORLD_INTEGRATION.md). SDL/EGL is6/6 exact; Android
remains0/6 exact. Original full-frame/117-pixel gates, actual GameResourceManager
activation, chapter flow, Switch runtime and Apple hardware remain open. UI is
excluded, and no game ELF/NRO/APK was built in this step.
