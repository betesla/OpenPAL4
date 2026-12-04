# Post-11100 route evidence

The adjacent JSON lists original paired-run 496 event crossing candidates.
`start`, `boundary` and `after` are grounded samples from the cited event
records; `script_start` is the previous script's assigned position, not a
measured continuous walking trajectory. The historic driver teleported both
processes to `start` and then crossed with W. Do not teleport or present these
points as a verified walk: the missing portions may contain obstacles, height
changes or encounters. The original source and native comparison used a
controlled CRT random state. Retain the actual route and trigger receipts when
validating ordinary input.

The M01 tomb record gives no trustworthy story-start pose here; sample the live
player at 11100. The 11400 script sets (130,-128,-948) and the observed loaded
scene is M01/3; the active exit record still identifies scene 1. Q01 func1004
places the player at (-2308,-119,-1302) on Q01/Q01. Cabin func2004 leaves the
player at (-139,6,52) in Q01/N02; func1003 then places the player at
(-590.3,56.1,-442.8) on Q01/Q01. These are script reference poses, not commands
for this diagnostic.

Source: `game/ports/windows_rw/renderware/q01_early_mainline_comparison_native.md`,
`game/ports/windows_rw/renderware/m01_shadow_texture_crash_native.md`, original M01.cs
and Q01.cs, and the individual JSON records under the source directory. The
treehouse evidence includes 191 poem samples and an explicit Pal4B Escape
skip, not natural movie completion.

`ArenaSource::ReadOriginalDescription` assigns `world` and `scene` separately
from the requested values; `LoadArenaResources` checks they match. Thus M01/2
means `world == "M01"`, `scene == "2"`, not `scene == "M01/2"`. Scene names
for the other relevant areas are `"3"`, `"Q01"`, `"N02"`, `"N03"` and `"1"`
for M02/1. The event record scene mismatch above must not replace the actual
loaded scene observation.

## Floor graph candidates

`test_chapter_story_route_plan.py` uses the existing `maze_floor_route.py`
A* and exports files under `test_chapter_story_waypoints/` for direct use by
`MainlineWaypointInput`. Original collision geometry was exported with
`pal4_navigation_geometry_probe` from the original game packages to
`H:/PAL4/objs/story-route-plan-20261112/`. `report.json` records graph sizes,
floor heights and missing routes. Candidates have at most 64 points and append
the historically sampled far side of each EVF crossing. For the A* section,
compression samples every two units and checks coverage by the chosen floor
triangle corridor. This does not check walls, floor height along compressed
segments, actor clearance, event direction, dynamic obstacles, or encounters.
The final EVF crossing is based on historic ground samples and was not checked
by the corridor compression. Every file requires ordinary-input validation.

The available files cover `m01_tomb`, `m01_exit`, `q01_house`, `q01_tree_n02` and
`q01_tree_q01`. Tomb begins at the measured original 11100 save position
(504.048,42.740,351.686), not necessarily the current run's position. Exit
begins at the script's 11400 position. The tree route uses separate N02 and
Q01 files, selected only after the corresponding actual scene transition.
Confirm the live starting pose before using any file; otherwise replan from it.

For `q01_house`, center-to-center paths leave the 205-triangle chain's X/Z
coverage. The planner retries with shared-edge midpoints and applies the same
coverage check, producing 32 points. This resolves that offline geometric
check only; it does not prove the complete departure route. Generation and
local corridor checks can be repeated with:

```text
python game/tests/routes/test_chapter_story_route_plan.py H:/PAL4/objs/story-route-plan-20261112 game/tests/routes/test_chapter_story_waypoints
```
