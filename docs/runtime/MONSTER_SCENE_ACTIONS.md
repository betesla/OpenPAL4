# Monster scene actions

`MonsterSceneActions` connects the scene's owned actors to the shared
`MonsterActionDispatcher` and `MonsterObjectInteractionCallback`. It visits
actors in `SceneMonsterInstances::OriginalTraversalOrder()` and routes history
record release to the specified actor's `MonsterEncounterStorage`. The supplied
`MonsterSceneActionInteraction` reads actor images, source radii, the scene wall
mesh, and a borrowed controlled-actor snapshot. It enters other actors through
their own scheduler and task owners. Unknown identities are errors. The manager
identity is required for history cleanup because actor address spaces overlap.

The native frame also traverses active arena skill records via
`ArenaSkillManager::ForEachObject` and `MonsterDistanceTrigger::Process`.
`MonsterSceneSkills` now visits the real first array owned by `ArenaSkillState`
through its `VisitObjects` boundary; see `MONSTER_SCENE_SKILLS.md`. No alternate
empty skill collection is provided.
The M01/1 composition test loads the original Steam game data and exercises
group traversal, target height, pursuit entry, owned history release, task
cancellation, repeated entry, and rejection of a foreign record. The arena
skill creation and full scene integration remain separate requirements; original-game
behavior equivalence remains unverified.
