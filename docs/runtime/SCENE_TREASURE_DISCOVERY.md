# Scene treasure discovery

## Passive discovery while moving (VK, #250 / #279 / #280)

The minimap skill below is **not** the trigger for hidden objects. In a dungeon,
tap the HUD portrait, then select two portraits in succession in 队列 to swap
them; put Han Lingsha on the far left (Pal4db.db Tutorial 1, HelpTips 9/18/22).
Keyboard Tab, controller left-stick click, or an Android
custom field button “换队长” also cycles the leader. Move near the object, then
interact. No rage is required. Switching in place is not a movement step.

Original x86 PAL4.exe (SHA-256
`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`):
the movement tail of 0x424750 calls 0x425C30 with player index 1 in control+0x4c.
The visitor 0x425C60 requires hide, not visible, and v+132 (0x59A880:
research enabled and uses nonzero). If v+148 (0x485210) is set, vertical
distance must be strictly below twice the actor bind radius (0x443F80).
Planar distance must be below three times the world radius. 0x51CEB0 sets
visibility, zeroes the clump color and inserts it into the world; fade queue
+636 restores all channels over 1.5 seconds. The SDL movement callback now
uses this visitor and the shared world fade queue. A cold restore of a visible
Machine originally hidden in the GOB also needs world insertion, without
triggering the Machine's visibility handler a second time.

Steam GameObjs.gob and CSB checks:

* M07/6, story 41602: `bigBoom` at (-2.05, 85.66, -1372.40) is a normal
  object with no height limit. From (-24.91, 0.66, -1345.70) the planar
  gap is about 35. `func7006` checks `item102`: already visible shows the
  opened hint, otherwise puzzle 4 must be solved to reveal the reward.
  The chest is **not at the wall**: `item102` is at (-539.49, 1.42, -7.50),
  west of the central platform. Do not confuse it with the passive discovery
  `item101` on the southern side. An isolated replay of the original CSB
  with the real OM09 object and supplied puzzle results verified failure
  leaves it hidden, success blends it in, and a second press, including
  after object-state restore, shows 机关已经开启 without another puzzle.
  That hint describes visibility, not whether the chest still contains loot.
* M09/3, story 60800: `item103` at (-2072.25, 892.77, 1510.80) is a
  height-limited, one-use Machine requiring player 1. The upper ledge in
  #279 is about 400 units away in 3D, whereas #280 is about 47 units away
  on the right level. The scene init changes entrances and MO001, not this
  chest. Do not reset spent uses or force it visible from the story number.

`pal4_portable_scene_objects_contract` covers both object types, leader and
range gates, disabled research, mid-fade color, repeated movement and cold
restoration. This is a synthetic fixture, not visual or device acceptance.

Separate hidden Windows VK runs with copies of story 41602 and 60800 saves
confirmed that switching from leader 0 to 1, then walking near each object,
changed both `visible` and `interaction_enabled` from false to true. M07/6
started at the report position; M09/3 approached from the other side at
(-2055.5, 892.77, 1504.6) to avoid an immediate encounter. These checks used
the live object state, not a forced interaction or a claim that the puzzles
or loot were completed.

Additional Windows VK comparisons used the original no-op movement tail
and the restored visitor with the same saves. At M07/6 (-24.91, 0.66,
-1345.70) and M09/3 (-2110.97, 892.77, 1537.64), the old path left the
target hidden. Both the restored visitor and the released 0.2.5 executable
made it drawable and interactive. On M09/3 inspect the live object log
before the nearby encounter takes control. These checks do not exercise
the Android renderer.

## Active dungeon skills (VK, #286)

Tap the skill beside the minimap (the purple censer for Liu Mengli), or
use C. This is not the run/walk button below the portrait. Android/iOS
touch selection requires the same enabled BtnSkill as mouse activation;
previously only the first two roles passed both HUD and state checks.

The original 0x47A790 reads the leader's action at +0xA48 and debits stat 8
before 0x521550. Insufficient rage uses GameString 0x6C without a debit.
Although Tutorial 19 mentions incense as an item, neither of these executable
paths checks or removes inventory. Combat stunts have separate requirements.

| Leader | Rage | 10-second scene record | Sound |
| --- | ---: | --- | --- |
| Yun Tianhe | 15 | OM05 trap | WF032.wav |
| Han Lingsha | 5 | Treasure.png (category 3) | WF033.wav |
| Liu Mengli | 20 | Enthrall at cast position | WF034.wav |
| Murong Ziying | 5 | Ore.png (category 2) | WF035.wav |

The live scene effect owner creates Enthrall at the original position, not
on a moving actor. MonsterDistanceTrigger (0x435150) writes type 2 to +0x730
within 150 units, without consuming the record. The timed update (0x5210C0)
retires the effect handle at ten seconds, or earlier during scene cleanup.
Monster status propagation into combat is separate from scene effect timing.

`SceneObjects::DiscoveryObjects` reads the current GOB-owned marker, visibility,
research, uses and hide fields. `SceneMinimap::UpdateTreasureDiscovery` passes
them through the shared treasure callback (0x522220); UpdateOreDiscovery uses
0x5222D0, requiring a nonhidden marker 1, visible with research enabled and
uses remaining. Both preserve unrelated categories and use the original UI
package's minimapIcon sprite cache. The view uses each image's dimensions and
the shared icon placement, fit and edge-alpha rules.

Regression targets: pal4_portable_arena_skill_state_tests (live records, effect
lifetime, monster distance boundary, sounds and minimap callbacks) and
pal4_portable_minimap_tests (synthetic PNG, coordinates, filtering, duplicate
casts, category-specific removal). For #286 use M06/1, 40900, near
(57.28, 0.6, 464.55): compare 19 vs. 20 rage and check touch, effect and
expiration separately. Component tests alone do not establish phone input,
actual particle rendering, audio playback or original-frame equivalence.
