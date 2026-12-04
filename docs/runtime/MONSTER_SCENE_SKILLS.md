# Monster / arena-skill traversal

`ArenaSkillState::VisitObjects` uses shared `ArenaSkillManager::ForEachObject`
(521510) against the owner-created manager and its actual first-array records.
The typed view contains the five words consumed by the existing 435150
`MonsterDistanceTrigger`. Only the active word is written back. An unavailable
manager or missing callback is an error. Other owner operations are rejected
during the visit; no copied or default empty record vector replaces the source.

`MonsterSceneSkills` resolves an actual actor by its scene manager token and
passes its actual image to the shared distance trigger. Distance uses the game
math tables; stop uses that actor's `MonsterBaseMotion`; animation queries and
selection use its real `SceneMonsterInstances` playback. The skill and monster
owners must outlive this service. Closed or foreign owners are rejected.

The initial arena-skill owner has no skill records. That is an owner state,
not evidence that retail skill creation/loading or restoration is implemented.
Those paths still reject unsupported factories/content owners. Nonempty retail
skill effects, full ChapterHost scene composition and PC same-input parity
remain unverified; the shared trigger's generated tests are narrower algorithm
contracts. This source addition does not remove the populated monster gate.
