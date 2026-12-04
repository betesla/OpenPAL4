# Monster scene collision registration

`MonsterSceneRegistration` borrows a real `SceneCollision` and original
`ObjectCollisionGeometry`; the caller must validate the geometry against the
model with `ValidateObjectCollision`. Frame and model callbacks must sample the
same live `SceneMonsterInstances` playback/transform. Eligibility must reflect
the actual atomic's 8452 plugin and patch/hierarchy rules; it is not a constant.
Register after the model and scene collision are ready, sync after pose changes
and before collision queries, unregister before destroying either owner. Sync
must not run during a collision query. A callback may unregister in the actual
collision event, as supported by `SceneCollision`.

The native 51C600 entry adapter registers mode 1, hard/proximity 0 and callback
monster+6D4 (or zero for the script-enter variant). 5A9530 is the monster
callback and requires a genuine combat parameter/interaction dispatcher;
the host must route it separately from EVF events. A Linux focused test links
the production SceneCollision and verifies contact callback, moving geometry,
unregistration and failure rollback. It uses synthetic triangles, not a PAL4
model, and does not establish original PC parity.

Active-character registration is separate: 51D1A0 appends `{object, 2.0, 0}`
to +28C and clears state +1F0. Its real consumer 51A0B0 advances each frame,
updates actual clump material RGBA and, only when elapsed is strictly greater
than duration, invokes ScriptOnRemove5 and removes the record. Production
`ActiveCharacterFade` owns the records consumed by the shared 51A0B0 algorithm
and updates the same `AtomicDistanceInstance` material state read by drawing.
Material updates run shared 662610/6625D0 over the instance's actual atomic
to geometry and geometry to material mappings, including the conditional
geometry flag update. Unreferenced materials and other actor instances remain
untouched. Geometry flags come from the original DFF metadata; legacy actor
transports without those flags are rejected before a fade record is queued.
8450 initialization itself may already set flag 0x40 on referenced geometry;
the focused owner test verifies the resulting state and orphan isolation, not
an independent rendering-equivalence claim for the flag.
After the 8450 reset, the distance owner now dispatches the restored atomic
callback instead of unconditionally invoking the 8450 wrapper. A focused test
confirms a previously distance-culled atomic returns to the original callback,
white material and collision eligibility, including repeated reset. This is
not an 8452 or 8449 reset: neither plugin's live callback/queue owner is yet
bound to the portable scene.
Its required leave callback must carry out the actual 51CB70 teardown. The
caller must enforce and clear +1F0 on successful registration and keep each
borrowed material owner alive until removal. Case-insensitive duplicate names
are rejected. The caller must advance this queue in original frame order.
Original world update 519D50 invokes 51A0B0 after the object updates. World
render 519C50 separately invokes monster render 437C80; the game entry exposes
these through 58EFD0 and 58EF50 respectively. Their outer scheduling order is
not established by these call sites. The 8450 atomic render callback leaves
colors intact for an already-near atomic, overwrites them in the final 50-unit
distance band, and restores white when returning near from that band. Both host
and Android x86_64 tests exercise those actual plugin states. The leave callback
must tolerate retry after a partial failure; failed callbacks retain their queue
record and borrowed owner. Invalid frame times are rejected before mutation.
These focused tests do not establish complete 51CB70 or ChapterHost integration.

`MonsterSceneLifecycle` binds to the runtime and runs the shared queue after
the actor update. It owns the actual collision registrations, clears +1F0 on
accepted enqueue, and on strict overflow unregisters collision and graphics
membership and resets the 8450 plugin. Actor and source identities remain
stable for the manager traversal. Construct it only after actor and graphics
creation, and destroy it before either runtime or graphics/collision owners.
Before fade consumption, each still-registered collision shape is synced from
the actor's current sampled frames and instance transform, so the next player
query sees the updated geometry. Original M01 tests move an actual actor and
verify contact leaves the old location and appears at the new one on Android
and host. Removed shapes are skipped by later sync and shutdown.
On completion it also clears the actor's actual `+564` character collision
binding using shared `CollisionActor::ClearBinding`. Native 51CB70's
`GetObjectProperty` leave adapter uses the same operation before unregistering
scene collision. The M01 contract checks the binding survives exactly two
seconds, then clears tree/face and callbacks while retaining unrelated fields.
The preceding camera step uses shared `CameraRenderObject::Cleanup` on the
actual embedded image at +38. It accepts borrowed world/clump/frame/target and
current raster values and clears their bookkeeping as the original does; it
rejects an owned camera, raster, pipeline or texture because their portable
release services are not bound. Weapon clumps and nonempty effect systems for
the 51CB70 cleanup paths are likewise rejected before enqueue and checked
again before completion; no resource is silently treated as released. Empty
effect IDs with a zero system do not trigger the rejection.
If a missing owner is discovered at completion, the queue record and collision
binding remain; `MonsterSceneRuntime::Advance` nevertheless marks the runtime
failed when it propagates that exception, so normal scene-frame retry is not
currently supported. The focused retry check invokes the lifecycle directly.
This is partial 51CB70: populated camera and hand/effect resources, 8452 and
geometry plugin cleanup are not yet supplied by this owner. The ordinary actor render is gated by
+1F0, while the original separately renders world clumps; the latter path has
not been connected for these fading instances. Do not treat this as a visible
fade or lift the production gameplay gate until those owners are integrated.
