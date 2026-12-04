# librw Effect Camera Frame Snapshot

`LibrwCameraFrameSnapshot` is the checked utility for cloning and restoring an
actual RenderWare camera frame hierarchy. Construction requires the same current,
initialized, idle `LibrwDevice` that owns the live world camera. It clones that
camera's actual `rw::Frame` hierarchy with `Frame::cloneHierarchy()`; the clone
stays private to the graphics layer. `Restore()` validates that the same device,
camera and frame are still current, applies the cloned root matrix with
`COMBINEREPLACE`, and synchronizes attached camera objects. `SnapshotMatrix()`
exposes the actual cloned root matrix to a graphics-layer lifecycle adapter, and
`Destroy()` retires the clone after the caller's shared `ApplyTransform` step.
Destruction performs any missing restore before retiring the cloned hierarchy.
This split matches shared Pause's apply-then-destroy callback order.

This follows the native CameraObject lifecycle: the original host clones the
context camera frame at Start and restores its saved local matrix before
destroying the snapshot at Pause. This helper restores only that root transform,
matching that call path; it does not restore RenderDevice projection state or
camera selection. `LibrwDevice::setCamera` and the platform frame owner continue
to own those values.

`LibrwEffectCameraObjectHostFactory` now creates a librw-backed host per
CameraObject. It owns actual source/parent frames and cloned camera frames,
keeps RenderWare pointers private behind checked logical tokens, reads the
object's BinaryXml configuration, and forwards named-target reads through an
injected resolver. Parent readiness and queue membership remain injected per
Dialog. Camera target transforms are copied into ordered pending operations and
must be applied after `PrepareFrameCamera()` and before `BeginFrame()`; applying
them during task advancement would be overwritten by the base camera pose.

The frame adapter distinguishes two address-shaped fields in the shared
runtime contract: `frame + 4` resolves to that frame's logical parent token,
while the value returned by `ObjectTransform(frame)` exposes the actual 64-byte
LTM matrix word view. Both are checked against registered frame/transform
owners; neither is treated as an arbitrary host pointer.

The public `EffectCameraObject::Transform()` view is a separate affine 4x4:
the host maps RenderWare right/up/at/position vectors and inserts the affine
homogeneous terms. Its raw matrix-word view continues to retain the native
flags and padding words for shared camera algorithms.

The host uses the same `Frame::cloneHierarchy()` lifecycle directly; the
snapshot utility above remains independently testable. The factory binding is
not a queue router. EffectPlayback now passes each root Dialog's actual slot
token and effect group to the factory, and supplies its own live facet and
stored TargetList readers. Platform composition provides the shared instance
counter and binds the factory before creating effects. A missing target follows
the native initialized-zero result. The new concurrent identity and target
contracts have passed syntax checking but still require an offscreen run.
The original CA11 CameraObject has passed a standalone offscreen
check (`pal4_ca11_camera_object_contract`): its matrix changed on the live
device camera and was restored on stop. Full retail CA11 playback and
`EffectCameraObject` now implements the target facet used by `RevoluteTask`.
IDA vtable bytes at `0x84A238` confirm facet `+12/+16/+24` dispatch to
`0x607FA0/0x607FB0/0x607FF0`: inherit-current byte `+44`, locked-look-at
byte `+47`, then world-look-at output. The portable adapter translates the
shared scheduler's generic camera predicates to those exact fields and uses
`EffectCameraConstraints::Apply` for the pivoted transform and bounded position
update. `EffectSequence` binds each CameraObject as both task targets, while
the shared task interface retains its legacy method names. The offscreen
`pal4_ca11_camera_object_contract` covers camera create/update/cleanup; CA2/CA3
retail RevoluteTask playback still needs an original-asset runtime run.

`tests/librw_camera_frame_snapshot_tests.cpp` is the GL3/SDL offscreen contract:
it submits the named portable CombatCamera pose to the actual `LibrwDevice`,
mutates the live frame, restores from the native snapshot, then exercises
`beginFrame` and a real librw frustum query with the restored pose.
