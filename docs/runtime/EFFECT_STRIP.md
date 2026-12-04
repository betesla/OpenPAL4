# Ordinary StripObject portable integration

The original factory63E310 creates the0x12C ordinary StripObject. This is not
DynamicStripObject. EffectStrip reuses the PC/shared configuration, control,
properties, color, frame, updater and world-facet implementations. EffectSequence
owns the real object, task bindings and retirement order; EffectPlayback preflight
admits StripObject while retaining errors for unsupported factories.

Ordinary StripObject now exposes its original RotateTask and PositionTask
facets through the shared slot resolver and real transform state. The focused
task and preflight contract passed, including the original H_081 configuration,
mesh, UV and lifetime checks; see
`H:/PAL4/artifacts/combat-mainline-20261111/strip-facets-root-20261112.log`.
Other task facets remain subject to their own bindings.

## DynamicStripObject (2026-11-11)

`EffectDynamicStrip` separately owns the original dynamic object and its live
segment list. It uses the shared configuration, facets, visual setup, segment
aging and indexed vertex generation; the portable renderer consumes those
world-space vertices with the authored texture and blend mode. The actual EFF3
resource includes a nested DynamicStripObject with width 100 and lifetime 2.
The task scheduler binds its Position and Rotate facets to the original slot
resolver. Track and Revolute remain unsupported for this object.

The new object, scheduler and renderer pass strict syntax checks. An independent
host build of the synthetic movement/drain contract passed after fixing the
original texture-path handling. The EFF3 playback, resulting pixels, original-PC
comparison and complete combat continuation remain to be run. In particular,
resource creation is not evidence that its animation or visual output matches
the original.

StripAtomicObject::EmitMesh and GeoPlaneObject::MeshData expose the game-owned
mesh data already used by the PC builders. The PC path retains its SDK normal,
sphere and resource APIs. No private SDK bounding algorithm was introduced.
The cylinder form consumes the original strip path and emitted strip triangles;
it does not substitute the unrelated ordinary CylinderObject mesh.

The owner retains the original-CPK decoded texture, mesh and state. Straight-strip
UV animation updates the actual mesh consumed by the renderer. Lifecycle,
visibility, reset, timed color fading, scaling and parent attachment use those
same owners. EffectObjectCounts::cylinders is an inherited misleading field name:
it represents the original system+164 visual count shared by these classes.
No offline Python cache or generated game asset is a runtime dependency.

## Executed evidence, 2026-11-10

Evidence root: `H:/PAL4/artifacts/switch-strip-object-20261110/`.

- Nine shared original contracts and the original-resource Strip contract pass.
- Linux and Android portable contracts cover plane/cylinder creation, alpha254
  clamping, task facets, hide/reset, UV mutation and construction-failure cleanup.
  The preflight regression verifies admission without consuming gameplay random
  values, and retains rejection of the unimplemented BillBordObject.
- Original M01 Jeffect001 resolves to effect H_081. Its referenced straight strip
  uses tex/HY/113.dds, two triangles, scale2 and X rotation90 degrees. Linux and
  Android emit byte-identical state/matrix reports and vertex/UV bytes.
- Isolated real GPU draws change340980 RGB pixels on Linux and340547 on Android.
  Unscaled800x600 shown/hidden captures, pairs and absolute RGB differences are
  retained. This proves rasterization of that primitive, not original-PC image
  equality or display of the full Jeffect001 effect.
- Eight affected source syntax checks pass on Switch and Android ARM64. Four
  complete IDA byte ranges match the canonical original PAL4.exe. Byte identity
  is static source evidence, not runtime behavioral equivalence.
- The existing backend regression now links after its actual ActorShadowMask
  dependency was declared. Its first strict GLES/librw comparison still fails:
  1355 pixels differ, maximum RGB channel difference1. The failure and difference
  image are retained; the assertion was not relaxed or reported as passed.

The existing matrix adapters have not independently passed original-PC live
numeric equivalence for this object. The non-additive cylinder blend path also
has an inherited-state limitation; H_081 uses the straight/additive path.
These results do not establish universal original render-state equivalence.

## Current mainline boundary

Follow-up: Billboard and Sound3DObject/PlaySound3DTask are integrated, and the
mobile particle lifetime guard is corrected. Actual continuation now reaches
instruction705/Jeffect002/PositionTask; see EFFECT_SOUND.md. The Billboard failure
below is historical. Full chapter/battle and original-PC image parity remain
unaccepted.

Linux/Android original-CPK M01 continuations still stop at func2002 instruction529,
now because the same H_081 container also requires BillBordObject(factory63E3D0,
state0xA8). It initializes all referenced objects before playback, so there is no
accepted Jeffect001 frame yet. Both runs retain3150 draws,15 dialogue records,
1141 movement records, story10400, no battle request and strip_frame_captured:false.
The controlled Combat host and preset diagnostic entry remain explicit; these
runs are not normal-route or playable-battle acceptance. No APK/NRO was built.

At this historical boundary the next work was the actual Billboard owner using shared EffectSystemObjectF,
EffectVisualObject and GeoPlane game logic, with the actual scene camera bound
at the original frame callback. Do not skip the object or synthesize completion.
After the complete effect plays, continue the same route to the first real battle
request and compose the production Combat state, operations, result and return.
