# Scene treasure discovery

Ling Sha's scene action uses the shared original `MinimapSceneUiSkillAction`
and `ArenaSkillManager` paths: five rage, original `WF033.wav`, and a ten-second
first-array record. Other unreconstructed role actions remain unavailable.

`SceneObjects::DiscoveryObjects` reads the current GOB-owned marker, visibility,
research, uses and hide fields. `SceneMinimap::UpdateTreasureDiscovery` passes
them through the shared treasure callback and research predicate, preserves
other icon categories, and loads `minimapIcon\\Treasure.png` from the mounted
original UI package. The map view uses the image's original dimensions and
the shared icon placement, fit and edge-alpha rules.

The Windows build and portable minimap contract passed on 2026-12-01.
The contract exercises filtering, coordinates, duplicate casts and
category-specific removal using a synthetic PNG. Actual Ling Sha input, the
original texture dimensions and a same-state visual comparison remain unverified
until the Windows Vulkan test is run. Normal player selection is not changed.
