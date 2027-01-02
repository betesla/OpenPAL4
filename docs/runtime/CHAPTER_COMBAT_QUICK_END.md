# Chapter Combat quick end

`ChapterCombatQuickEnd` provides the Player candidate and event services for
`ChapterCombatRenderHooks`. Candidate tokens borrow the actual current Player
stage and select its first actor, as in the native stage iterator. The caller
must supply the real Player Fled lifecycle; this owner has no substitute for
it and does not trigger quick end on its own.

`ChapterCombatPlayerFled` supplies Player virtual slot +532 through the shared
`ActorManagerStateEvents::Fled` and the Player branch of
`CombatActorEventCallbacks::HandleFled`. It writes state6, dispatches the real
typed state and flee events, forwards property slot80, and dispatches result2
through the shared event bus. `ChapterCombatLiveBattle` separately binds
Monster Fled to `ChapterCombatBattleFlow::MonsterFled`.

## Automatic combat versus the timeout

Checked against the x86 PAL4.exe matching PAL4Source's IDB input
(`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`).
These are static checks, not an original/port replay comparison.

- Choosing Yes at the field prompt and the direct automatic preference both
  pass 1 to 0x58B270. This is not the in-battle repeat-action input.
  At 0x57C290 the ready Player bypasses the manual UI in quick mode and
  calls vtable 0x845010 +392 → 0x539B10 → 0x55F790 (AI). AI item lookup
  at 0x8458CC +48 is 0x5A92D0, which returns zero. A fallback to a normal
  attack when no appropriate skill is available is not a lost turn.
- `SystemManagerUpdate::OutOfCombat` is the quick-mode scheduler: it uses
  20 ms increments until a turn is available, not the render frame duration.
  Separately, 0x575F40 checks accumulated battle time against **20 seconds**.
  A random remainder below 500 out of 1000 sends `quick_end`; otherwise
  the first Player receives +532 (0x52C120, Fled), or an empty stage sends
  `quick_end`. At 0x538040 a quick-mode Player turn counter already at
  least 50 also calls +532. Neither path sets defeat unconditionally.
- `CombatSystemUi::EndSequence` synchronizes Players before publishing the
  result. Current HP is word 58, not maximum HP. `WorldState::ApplyCombatReturn`
  removes retained participants on victory (1), but leaves them in the world
  on escape (2), with five seconds of protection when byte +519 is clear.
  Escape is not a heal. A field defeat (0) goes to Game Over.

## 2026-12-28: active party and ineffective automatic attacks

The VK ports deliberately diverge from PC in **one fallback**. If an AI
Player would fall back to a normal hit, and every living opponent has at
least 100% physical extraction, try an affordable, learned attack spell.
Reject elements absorbed or reflected by any of those enemies; reuse the
normal command, skill, target, MP and task checks. If no spell qualifies,
keep the old fallback. Direct attacks, confusion, monster AI, ordinary and
mixed encounters keep their original selection rules. This is not a damage,
drop-rate, item-use or victory-condition change.

Windows VK hidden replay, original data, no HP override, seeds 1, 314, 5000,
16482 and 42915. These are independent local saves at the reported locations,
not the reporters' files or a synchronized run of the original executable.
Each row used identical save bytes before/after the AI change:

| Location / instance | Result |
| --- | --- |
| M02/3 20200, m02-05-03 (2503) | Slot 5 below, start at (650.999, -843.921, -1483.06). Before: 1/4/10/1/6 Player AI choices respectively. After: one in each run, 100 enemy HP to zero, 15 MP spent. Seed 5000 previously left Lingsha at 26 HP before settlement. Both Players at 0 MP in a separate negative control: no free spell, actual defeat. |
| M02/1 20200, m02-01-07 (two 2504) | Start at (-704.0654, -810.9555, -975.9581), 339/121 HP. All five wins; identical turn counts, decision counts and observed HP loss before/after. |
| M03/1 20800, m03-03-02 (two 2507) | Start at (-1013.329, -21.29868, -291.9356), 581/1 HP. Same counts and HP loss before/after; five wins. At seed 16482 the 1 HP Player fell before acting. The other Player won at 361 HP (422 in a separate ordinary default-input battle). The fallen Player was at 0 in battle and 1 on scene return. |

At seed 16482 ordinary default-input combat also won M02/1. Against 2503
it used items and physical attacks, leaving 98/100 enemy HP at the 45 s
test limit. This incomplete run is not a defeat. `check_quick_retries.py`
reports the maximum observed turn, AI decisions, entry from reserve and
cumulative observed HP loss per actor. An AI choice alone proves neither
a hit nor its source; HP deltas can include status damage.

M14/1, m14-01-02, seed 16482, (-1314.437, -198.2078, 1987.283):
the 100600 full-party save won without replacement. A separate 101400
fixture starts three Players at 100 HP each and reserve 1002 at 2348.
The old build threw `Combat replacement slot is occupied`. Read the live
mirrored slot at +668, not the role record. Leave stage, release only the
current motion binding, and mark the vacated roster entry reserve before
reusing its slot. Both ordinary and quick battles now continue after the
three falls. In quick mode 1002 casts 5018; defeat only follows her own
death. With reserve HP set to zero in a separate copy there is no swap.

Windows VK SHA-256: old crash control
`524a314f1590ac851bbfd13dfe20ef9abfcc687ba312f3d71acec887e1cdbdf1`;
tested fix `4c9e4284154e57bb2255c063229f3431ec3477b423fdba32ab8e26cb4133033e`.

## VK observation

Read the terminal observation in `combat-inputs.jsonl`, not the initial
`system_result`. Check `game_over` versus `scene_return` and the numeric
result; compare `battle_final_players` to `scene_after_combat`. AI branches
and targets are in `runtime.log`. If `route-inputs.jsonl` ends at
`combat_input_handoff`, the route's final monster snapshot is **before**
combat resolution, not evidence that a defeated actor remained registered.
For one prompted encounter with `--test-combat-post-frames 5`, the VK driver
also saves `monster-scene-after-combat.json` on the last requested frame.
Run `python game/tests/routes/check_quick_victory.py <logs> m01-03-03`
(substitute the encountered scene instance). This checks that no manual turns
were injected, the final result was a victory, HP/MP/rage were written back,
and the same monster went from active and registered to inactive and removed.
Use a private save with the encounter preference set to ask, not a story
survival fixture or a test with player/monster health overrides.

PC VK executable SHA-256
`08fe595668acf2da55fdf98e25ac69c753130d1e105732541a82cc417dc20e3d`,
hidden, seed 16482, prompt → Yes, no stat overrides or manual commands:

| Scene / story | Encounter | Observed |
| --- | --- | --- |
| M01/1 10600 | m01-01-02 | Solo Player, 237/257 HP. Two fallback normal attacks killed two 30 HP enemies. 198 HP at settlement and after return. |
| M01/3 11400 | m01-02-01 | Three 30 HP enemies reached zero; victory and scene return. |
| M01/3 11400 | m01-03-03 | Enemy HP 70 → 9 → 8 → 0; victory and scene return. |

With post-combat reporting enabled, all three encounters passed the checker
with seeds 1, 314, 5000, 16482 and 42915 on Windows VK (15 victories).
The checker rejected an unrelated, still registered monster. A separate M08
encounter against two 1350-HP enemies reached Game Over with all three
Players at zero HP; a deliberately boosted copy won that encounter. The
boosted case is a control, not a normal progression test.

Repeated launches **without** `--test-combat-seed` loaded byte-identical
copies of each save. M08/1 (50600, two 2523s) started at 977/722/848 HP each
time. All three runs ended in defeat, but the three seeds differed and the
enemies' remaining HP were 1287/1282, 793/1350 and 1151/886. M01/1 (10600)
won all three retries. At seed 16482, M08/1 also lost with the ordinary battle
UI and scripted default inputs instead of quick combat, without HP overrides.
This compares independent launches, not repeated in-process reloads or
optimal manual tactics. A losing streak alone does not imply seed reuse.

These were independent local saves, not the reporters' saves or Android
device runs. They do not establish why a reported encounter failed.

## Same-save comparison (M02/3)

For #201, the closest original scene spawn to (590.7636, -848.9715,
-1498.328) is `m02-05-03` at (582.77, -833.51, -1448.43), about 50.5
horizontal units away. The original M02/3 mstInfo table assigns model 404
and a single monster 2503 (雾灵, level 5, 100 HP). Proximity alone is not a
combat receipt: verify the instance name in `runtime.log` and the actual party
in `combat-inputs.jsonl`. #182 reports the same scene and story, not necessarily
the same instance. The M03/1Y table has zero field spawns; do not assume a
night hunting story encounter there used the same automatic combat path.

Use an independent copy of the original M02/3 story 20200 archive in
`<private>/save/5.dat` for each run. The local slot 5 reference has 401/465
and 185/347 HP; the other slot 6 reference has 522/522 and 378/396 HP.
These are different starting conditions and must **not** be pooled as retries.
Keep the prompt enabled. With `F` set to `game/tests/routes/vk_story_fixtures`,
the hidden VK player arguments from the repository root are:

```text
--hidden --data <gamedata> --save-root <private> --logs <logs> --load-slot 5
--test-loaded-story 20200 --test-position-scene M02/3
--test-position 590.7636 -848.9715 -1498.328
--route <F>/shouyang_main_inputs.txt --route-waypoints <F>/m02_quick_05_03.txt
--test-combat-inputs --test-combat-post-frames 5 --test-seconds 90
```

Keep the same save and vary only `--test-combat-seed` for controlled runs;
omit it for ordinary independent launches. The skill-system clock is sampled
on construction, not freshly sampled on every turn. Compare the actual receipts:

```text
python game/tests/routes/check_quick_retries.py --run <a>/save/5.dat <logs-a> --run <b>/save/5.dat <logs-b>
```

The checker compares save bytes, instance, starting actors, HP/MP/rage and
equipment. It requires a real EndSequence and matching terminal application
state. A victory-only route can exit with code 5 on an escape as well as on a
defeat. An observed Game Over with a surviving player is flagged for review
instead of being counted as a confirmed wipe. Do not infer a seed reset solely
from matching initial seed values when reloading inside the same process.

The mode-2 `quick_end` subscriber reuses `CombatStateReset::Advance`: for
phases 2 through 5 it validates the live SkillSystem, resets and cleans the
actual task queue, iterates the first Monster roster, applies the original
negative HP delta and invokes the supplied actual death lifecycle, then
synchronously dispatches `combat_over` with an `ObjectMemory` payload of 1.
The cursor is retired on exceptions. Event handlers and borrowed battle owners
must outlive this object. Unsupported queue reentry and missing model, stage,
SkillSystem or death services remain errors.

`quick_end_original_fixture.cpp` provides a destructive,
controlled contract for a separately started original encounter. It requires
real battle and Fled owners and is not connected to the ordinary battle driver.
The separate `player_fled_original_fixture.cpp` exercises the
Player Fled order on another fresh encounter. Both are destructive controlled
fixtures. Ordinary quick victories do not exercise the timeout fixtures.
