# Actor-Controller Save Restore

`RestoreActorControlSaveConfig` feeds the staged Actor-Controller document
through the shared `PalActorControlConfigInitializer` (0x427160). This writes
the saved `m_isNeedBlendTailAngle` flag and runs the original leader-dependent
minimap, movement, floor, camera-audio, controller input, and reset callbacks
in original order.

The caller must pass the live writable `PalActorControlState` after the saved
player and scene owners exist. `IActorControlSaveRestoreRuntime` makes each
scene callback required. It intentionally has no stub instance that could
pretend the document was applied. The save reader has already validated the
1.1 document/root before staging this `BinaryXmlNode`.

`ChapterActorControlSaveRestoreRuntime` now resolves the actual ChapterHost
leader, movement surface, floor manager and camera. It invokes the existing
controller input and reset helpers. The Q01 missing-minimap branch is accepted
only after original package absence is verified. Camera-audio values restore
the actual CameraFollow numeric listener; its platform report remains
`spatial_output_bound=false`, so this does not claim spatial audio output.

The cold Q01 original save path passes through this provider in the Linux
mainline probe (`save-load-q01-20261111-host06`). Switch build/deployment and
other saved scenes remain separate acceptance steps.
