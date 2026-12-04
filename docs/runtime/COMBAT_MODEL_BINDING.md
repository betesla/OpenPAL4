# Combat model binding

`CombatModelPool` owns original PALActor DFF/texture/animation resources and
`ActorPlayback` instances and uses shared `ActorManagerActorPool` take/return
policy with the original cache limit 12. `CombatModelBinding` uses shared
531690 refresh and attachment sequencing. Its checked-out `View` exposes the
actual Actor and playback together with the registry parent and formation
position for the Combat scene owner. Slot 6 retains the three original
`0xffffffff` float words; it is not a zero position.

The host must bind actual Combat activity, frame transform/slot initialization,
camera resources, and scene/effect deactivation through `ICombatModelLifecycle`.
All such services, the registry,
and pool must outlive their bindings. Call `Detach` before unregistering the
actor or destroying the pool; failed deactivation retains the model for retry.
Each checked-out child retains its registered parent through successful return;
a claimed Player cache retains its Player until the cache is closed. Pool return
may repeat deactivation with parent zero after a prior Player deactivation;
the service must clean actual owned resources idempotently in that case.
Each pooled child owns its scene association and optional typed child resources.
Pool return deactivates those resources; eviction or pool clear closes them
before destruction and preserves ownership on failure. Player equipment
receives the actual child rather than a copied Actor object.
Frame initialization resets the playback restart flag, selects the original
`z01` animation case-insensitively when present, and samples the frame
hierarchy. Original packed color initializes actual materials and renderer draw
colors; each child owns its empty camera state. The mandatory lifecycle service
still completes transform/slot work; native callbacks and SDK clump equivalence remain unverified.
The checked-out child owns its position, degree rotation and scale. Position,
rotation and scale changes rebuild the bound native root using the existing
resource-frame sequence (scale, X/Y/Z rotations, translation); rotation is
normalized by the original resource rule. The returned root matrix is the
instance transform consumed by the scene renderer. Position changes preserve
the existing rotation and scale, including during Combat Run. Renderer-backed
mutation must occur outside an active render visit. The focused librw M01
contract covers rotation, non-unit scale, movement and restoration; source
and test compile, but device execution remains a separate validation step.
Monster model access uses this same checked-out binding and rejects access
before a successful refresh. Bounds and secondary-clump updates remain the
responsibility of their resource owners and are not established by this frame
adapter.
`EnterScene` leases one actual `ICombatModelScene`; refresh and cache return
release that membership first. Failed release retains the child for retry.
The world consumer is documented in [world scene](COMBAT_WORLD_SCENE.md).
Explicitly detach before destroying dependencies; destructor cleanup failure
terminates instead of releasing resources beneath live scene members.
This does not complete Combat entry.
