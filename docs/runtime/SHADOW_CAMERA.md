# Original shadow camera adapter

2026-11-10: owned primary/auxiliary camera checkpoints now have current paired
SDK numerical and SDL/EGL/Android recreation tests. See
[component checkpoint and retained image failures](SHADOW_CAMERA_CHECKPOINT.md).
This does not enable complete chapter recovery or supersede historical fixtures.

`RenderBackend::createShadowCamera` returns a platform-free `ShadowCamera`.
Its librw implementation owns a real camera and frame and keeps an engine lease.
The public input/output contains numeric matrices, bounds, flags and RenderCamera;
it contains no SDK, GL, SDL or native pointer types.

## Original policy and library boundary

The adapter calls the existing reconstructed CameraResourceHelpers::CopyFrame,
SetClipAndWindow, UpdateTarget and CameraRenderGeometry::UpdatePosition /
UpdateFrustum. The five reviewed game functions (0x5FCC50, 0x5FCD80, 0x5FD750,
0x5FD7B0, 0x5FD7E0) match canonical I:/Games/original/PAL4.exe in the active IDB. Full-file
SHA256 is 9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3.
The stale disk file at the IDB's recorded launch.exe path is not the reference.

Frame cache invalidation, LTM access, translation, transforms and camera setters
use public librw APIs. There is no new frame/matrix algorithm. The optional
move-along-target branch uses the previously authorized, SDK-verified limited
Normalize compatibility module. Shared game camera code now lives in the
pal4_portable_camera_game target; shadow flag callbacks reuse that target,
removing their former duplicate source list.

## Distinct coordinate spaces

The caller provides both actual source-light modelling and world matrices,
including their original matrix flags in separate fields. Arrays use portable
affine layout (3/7/11 zero, 15 one), not a raw SDK matrix byte copy. Initialize copies the modelling matrix
once and sets original initial clip/window values and target. Update invokes
original LTM-copy/update-objects order; it does not equate modelling and LTM or
replace the original operations with a look-at camera. The original helper reads
modelling fields during target translation. These operations retain actual
librw frame dirty/cache behavior. Clip/window values follow both original
multipliers, rather than the earlier arbitrary probe camera.

The numeric source snapshots are borrowed input values, not a simulated light
resource. This module does not initialize actor light rotations or attach the
light to its original shadow hierarchy. The sibling [shadow light](SHADOW_LIGHT.md) now provides this lower renderer-owned
capability; its production activation remains separate work.
Lifecycle/resource creation operations outside this adapter's scope reject.

## Validation

A validation-only Win32 matching SDK oracle is in ../ports/tools/shadow_camera_oracle.
It pins rwcore.lib and links no game DLL. It runs hidden and silent, on the
secondary 1600x900 display with an 800x600 window, without activating or showing
it. Its runtime wrappers call actual SDK frame/camera/vector APIs with the same
shared original game helpers. The portable runtime never links this oracle.

96 controlled cases, each initialized then updated three times, cover four local
orientations, differing source modelling/world positions, six radii, both move
branches, special/ordinary frustum bounds, positive/negative projection depth,
and repeated target/source changes. Each snapshot compares 23 words: camera
position/basis, near/far/window, min/max and frustum type. SDK PC24 output is
compared by uint32 bit patterns, not epsilon. This does not prove every hierarchy
or original sunlight/actor pose.

The real CPK resource contract also feeds the prepared numeric camera directly
into librw mask drawing for 101/103/106/105, then executes shared downsample/filter
passes. New primary/filtered images are separate from the previous controlled
camera images. SDL and EGL must agree and comparisons include unregistered
side-by-side and absolute RGB differences. Update-before-initialize, nonfinite
target and context-loss/engine-lease retirement are checked.

Evidence root: H:/PAL4/artifacts/librw-shadow-camera-20261107/. Consult its final
integration-audit.json for completed checks, executable/source hashes and limits.

## Remaining production integration

The actual GPU-root light capability is available in [shadow light](SHADOW_LIGHT.md).
Complete CameraRenderObject ownership and production GameResourceManager dispatch
remain to be bound. The original
collision/sector ground projection, production populated monster owner and
same-input actual original shadow/full-frame acceptance are still pending.
ActorResourceFrame's shadow rejection remains. This adapter does not remove it.
No UI migration or Apple validation is claimed, and no Switch application is built.

The `*-original-camera-*.rgba` artifact names identify use of the shared original
camera algorithm with controlled numeric source inputs. They are not captured
original sunlight matrices or original EXE silhouette references. Exact SDK / SDL /
EGL agreement is limited to those controlled inputs. Real-game owner and image
acceptance remain separate gates.

The completed controlled comparison contains 288 snapshots per provider, with
23 exact words each and no differing word against the matching SDK for either
SDL or EGL. All 21 standard regressions, context-loss/lease checks, Linux real
menu/new-game smoke and Android x86_64/ARM64 builds pass. Sixteen SDL/EGL mask
images and twelve independent D3D9 texture-stage images are exact. Production
Q01 images remain byte-identical to the preceding baseline; actual original-PC
RGB MAE remains 1.6097159722. This retains the existing full-frame acceptance gap.

All 35 selected Switch sources pass devkitA64 syntax-only checks. No Switch
application object/ELF/NRO output or device deployment was requested. Apple
validation stays deferred by the user; Android builds do not establish device
runtime acceptance. The final audit includes current source and executable hashes.

RenderSequence now adapts the actual shared CameraRenderPass::RenderScene helper
to real geometry, mask and texture consumers. Optional stages follow the original
helper. See [owned shadow sequence](ACTOR_SHADOW_SEQUENCE.md) for scope and tests.
