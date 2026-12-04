# CAM_MGR Restore Slice

`RestoreSavedCameraManager` applies the staged `CAM_MGR` node to the live
portable `GameCameraSystem`. Call it only after the saved arena and leader
state are available, matching `GameSaveReader::LoadSlot`: ArenaCache, ARENA,
CAM_MGR, then Actor-Controller.

The helper reads the original mode, PIT, and YAW attributes. It lets
`GameCameraSystem::SetMode` select the shared `CameraModeConfiguration` values;
absent angles use that selected mode's live defaults. It leaves the restored
target and requested distance intact while applying the saved yaw, pitch, and
the original zero third angle.

This helper does not restore ARENA or Actor-Controller state and does not
integrate the main-menu load selection. A full load must build the saved scene
and player owners first. No save slot is declared playable until that complete
path is wired and run on Switch.
