# Original actor shadow light on the actual librw GPU root

2026-11-10: [owned light checkpoint](SHADOW_LIGHT_CHECKPOINT.md) adds numeric
capture/restore with an exact parent-state prerequisite. This does not remove
the actor/global Frame guard or complete chapter recovery.

`ActorRenderer::CreateShadowLight` is platform-free and only accepts a separately
loaded original shadow actor with explicit borrowed main skin frames. It returns
an owned `ShadowLight`; its CameraInput reads the real attached light frame's
modelling and LTM matrices for the existing ShadowCamera adapter.

## Real owner and hierarchy

The librw actor renderer now owns one shared ActorRoot. All actual GPU batch frames
are identity children of that root. SetInstanceMatrix updates that real root once;
it does not write a second unused shadow matrix. The original GameResourceManager
InitializeShadowLight policy creates a real directional Light and Frame, performs
86.900002 / 10 / 0 degree rotations in original combine order and attaches the
frame to the same root. The light is not added to the world's lighting list;
it supplies the shadow camera, not illumination for ordinary scene geometry.

The existing shared policy code is linked in pal4_portable_shadow_resource_policy;
it is not copied into a new implementation. The adapter overrides all operations
used by this initializer, following the existing native adapter's narrow use of
GameResourceManagerRuntimeStub. It does not implement a complete resource manager
or activate an actor's production shadow words. No native pointer is narrowed to
a logical 32-bit identity. The temporary policy state drives actual allocations
and attachments rather than an unused mirrored runtime object.

Only one light may belong to a live root. A successful renderer rebuild or renderer
destruction retires that root; later reads through its light reject. Native parent
storage stays alive until the light is released. Failed instance validation leaves
the existing light's local/world matrices unchanged. Native light/frame cleanup
precedes releasing the parent and engine lease. Context-loss reads reject and
cleanup must preserve objects in the replacement GL context.

## librw rotation rounding

Initial controlled SDK comparison found 2928 differing words. The recorded first
comparison and before-scale fixture remain in the evidence folder. Live original
7650D0 uses the binary32 degree/radian factor 0x3C8EFA35 and passes a rounded
one-minus-cosine to the matrix builder; upstream librw used two rounded operations
for degrees and kept direct cosine. This explains the observed low-bit drift.

PAL4 enables LIBRW_PAL4_ROTATION_ROUNDING in its vendored librw target. The small
patch changes only the existing public rotation builder's angle/trig rounding;
it uses standard double sin/cos and retains librw's existing matrix construction,
concatenation, frame caches and allocation. The upstream path is preserved when
the define is absent. No private SDK rotation, trigonometry or matrix algorithm
has been reconstructed. Native tests still call the actual matching SDK library.
Contraction is disabled for the PAL4 librw build; MSVC uses strict FP. O2/symbols
remain the build policy, with no fast-math or LTO.

SDK function ownership is retained in the exclusion manifest. Original 666200,
7650D0, the coefficient bytes and the five original camera helpers match canonical
I:/Games/original/PAL4.exe SHA256
9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3.
The stale file at the IDB's recorded launch.exe path is not used as the reference.

## Validation scope

The matching SDK light oracle reuses the existing NativeActorShadowLight adapter
and original shared initializer. It exports 288 local/world snapshots, 34 exact
words each, across live parent changes, rotations and nonuniform scale. Portable
SDL/EGL probes obtain the same snapshots from the real GPU actor's light and root.
The camera fixtures additionally distinguish local/world orientations and cover
the zero-length move direction. Neither suite substitutes epsilon comparisons.

Four real CPK shadow actors also use this light -> shared original camera -> RGB
mask -> downsample/filter path. New light-camera images are separate from previous
controlled cameras, with side-by-side and absolute RGB difference images. Existing
controlled masks and frozen Q01 production images must keep their prior bytes.
The standard runner still has 21 cases; these checks extend shadow-resource.
Lifecycle checks cover main-actor rejection, duplicate ownership, invalid instance
updates, rebuild/destruction rejection, no frame/light leak, context loss, engine
lease retirement and protection of a replacement-context texture.

Evidence: H:/PAL4/artifacts/librw-shadow-light-20261107/integration-audit.json.
It records which checks actually completed, sources, executables and comparisons.
SDK oracles run hidden/silent on the secondary 1600x900 display with an 800x600
window. GPU suites run serially offscreen. No Switch application is built here.

## Remaining integration

This completes a lower renderer-owned light capability and its actual mask consumer.
Complete CameraRenderObject resource ownership, GameResourceManager activation and
main animation/resource dispatch remain unbound in production. The original ground
collision/sector projection and same-input original EXE silhouette/full-frame
acceptance are still pending. ActorResourceFrame's shadow guard remains intact.
The main production game is not advertised as having finished shadows. UI migration
is excluded. Apple validation remains deferred; Android/Switch compilation evidence
is distinct from device runtime acceptance.

Current completed checks: all 21 standard regressions pass. Both providers match
288 x 34 light words and 288 x 23 camera words against the matching SDK. Twenty-four
SDL/EGL mask images and twelve independent D3D9 texture images are exact. Frozen
Q01 production output remains byte-identical to the previous baseline, retaining
original-PC RGB MAE 1.6097159722. Linux menu/new-game smoke, public header closure,
Linux dynamic dependencies and Android x86_64/ARM64 builds pass. The first EGL
lifecycle attempt used an incorrect resource directory; its log remains archived.
After correcting the test path, context loss, lease and retirement checks pass.
These results do not establish production shadow or device runtime acceptance.

All 39 selected Switch sources pass devkitA64 syntax-only checks, including the
rotation builder and new light policy boundary. No application ELF/NRO or device
deployment was performed. Apple validation remains deferred. The final audit
records current source hashes and the failed-then-corrected EGL test evidence.

The light now participates in an owned mask/texture sequence; see
[owned shadow sequence](ACTOR_SHADOW_SEQUENCE.md). Complete game activation and
world projection still remain open.
