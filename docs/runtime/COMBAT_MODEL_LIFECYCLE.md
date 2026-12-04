# Combat model material and camera

`ApplyCombatModelMaterial` adapts the shared 662610 clump/atomic traversal to
actual portable Actor material ownership. Original DFF geometry flags are now
retained; referenced geometries apply the original flag 8 -> flag 0x40 rule.
Packed RGBA updates shared material bytes and each corresponding Scene draw
color consumed by the renderer. Actors from legacy transports without geometry
flags are rejected. This does not implement SDK pipeline or lighting behavior.

Combat model `SetMaterialColor` now also forwards the packed value to the
bound renderer. The librw native resource updates its referenced Geometry and
Material objects; delayed Atomic submissions snapshot the current color and
modulation flag while retaining native UV handling. The M01 original-data
offscreen contract passes with a Player and two Monsters: a color change after
the actor draw leaves that frame unchanged and changes the following frame.
That fixture does not bind a deferred alpha queue, so it does not validate
the queued Atomic snapshot path.
Evidence is in `H:/PAL4/artifacts/combat-fade-regression-20261111/`. This uses
software rendering and does not verify the complete death sequence or Switch.

The shared alpha reset now addresses the body, left hand, and right hand in
original order. Hand attachments update their actual renderer materials and
CPU material data and can refresh their native alpha classification. Their
render call also accepts the caller's deferred queue. Production reset remains
gated: the Combat renderer does not yet supply its alpha binding until the
scene's two queue phases and actor component phase are connected. The hand
adapter has passed syntax checks only; queued rendering is not yet verified.

The DFF parser removes the serialized texcoord-count field (`0x00ff0000`)
from runtime flags. `ArenaSource` then applies the existing game's `|0x45`
preparation through the shared typed `RwGeometryFlags` adapter, separately from
parsing and material color updates. Actual SDK probes for models101/402 cover
141 atomics, all0x77 after this preparation. See
`H:/PAL4/artifacts/android-mainline-wave10/geometry-sdk-evidence.md` for source
and executable hashes and the non-native sample boundary; clump optimization
and other native-format geometries are not validated by these samples.

`CombatModelCamera` owns the real camera state and uses shared
`CameraRenderObject::Cleanup` only when all resource handles are empty. Disable
with either dimension zero follows the original early return and leaves state
unchanged. Nonempty cameras, rasters and pipelines require their real owners and
are rejected before mutation. Model transform reset, nonempty shadows, hand
effects and scene deactivation are not implemented here. The shared pool child
now owns its camera state and packed color, and binding refresh applies the
material traversal before the remaining mandatory host frame initialization.
This is not a full implementation of `ICombatModelLifecycle`.
