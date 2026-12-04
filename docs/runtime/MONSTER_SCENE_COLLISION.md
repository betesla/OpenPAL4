# Monster scene collision resources

`MonsterSceneCollision` reads the original PALActor model DFF through the
scene's `ArenaSource`, parses collision geometry and validates atomic/frame
mapping against its live `SceneMonsterInstances` model. Registration samples
the actual playback frames and instance transform; sync after movement or
animation changes and before collision queries. Borrow the same
`MonsterSceneGraphics::Distance(handle)` instance used by rendering, so 8450
collision eligibility observes the actual render-side plugin state. Destroy
collision owners before graphics, instance, arena source and SceneCollision.
Collision samples only the playback's cached frame hierarchy; CPU vertex
skinning is deferred until a rendering consumer requests vertices. Frame-only
and vertex sampling share the same clip/blend pose computation and cache.

RenderWare collision API 7A7540 and its static geometry sphere/line helpers
are unique `rpcollis.lib` matches; see
`../docs/third_party/renderware/ordered_7a43f0.md`. Their selection is by
morph target count, not Skin plugin. The object DFF parser permits Skin only
for a single morph target and uses the original geometry vertices and atomic
frame. Other collision parsers and multi-morph Skin remain rejected. The
native SDK match is static evidence; original live skinned hit coordinates
have not been compared.

The Linux resource test loads M01/1's eight original monsters from original
SceneData/PALActor CPKs, registers, updates instance positions, syncs and
unregisters all shapes. It does not drive a player into them: callback
dispatch and battle remain separate production integration work. The focused
registration test exercises the SceneCollision callback boundary with synthetic
triangles. This resource owner is not yet connected to ChapterHost.
