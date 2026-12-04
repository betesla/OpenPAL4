# Ordinary-input continuation toward the cave

This extends [the completed bow-collection diagnostic](MAINLINE_POST_WALK_INPUT.md)
with additional bounded direction input. UI presentation, movie/audio playback,
original-PC same-input acceptance and complete first-chapter acceptance remain
outside these diagnostic results. No position/story/script/selection commands
are accepted by the input-plan parser.

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/cave-input-20261110`.

## Diagnostic budget

The earlier fixed 6000-step budget left only 12 steps after the completed bow
checkpoint. The driver now permits at most 6000 opening steps plus the plan's
bounded length (maximum 10000). A still-unstarted post-walk phase at step 6000
fails explicitly as opening_step_budget_reached; this does not extend an
unbounded opening. The report includes step_budget. Game simulation remains
0.017 seconds per step and every loaded scene frame is actually rendered.

`sdl-approach1` completes 2342 plan frames at overall step 6988, beyond the old
cap. Its first 1342 parsed records match the previous SDL bow-completion run
exactly. `budget-regression.json` records this actual regression result.

## Route evidence

Original Q01 event records bind the cave entrance to func1006 at approximately
X -2363..-2240 / Z -1448..-1440. These coordinates guide human-readable input
planning only. The real collision/event/CSB owners still decide admission.

- `approach-cave.txt` / `sdl-approach1` holds both axes. In this chapter's
  original event-input mode, the horizontal axis rotates the actor; the route
  circles near the start instead of strafing toward a world-space destination.
  The final position is about (-515.54425,61.7092972,-285.319122).
- `approach-cave-turn.txt` / `sdl-approach2` first turns, then walks forward.
  It reaches roughly (-844.362183,87.159996,-947.962646), but does not reach the
  cave. The original func2006 event fires and finishes with no service calls
  because its body is conditional on story 10201; the current story is 10300.
  No script failure is observed. The trajectory is deflected; the report does
  not yet isolate which collision/floor rejection causes the deflection.

Both failed routes are retained. No movement/collision/game algorithm, object
radius or event boundary is altered to force entry.

## Read-only geometry aid

The explicit CPU-only target pal4_navigation_geometry_probe reuses
ArenaSource::ReadOriginalCollision to read the original CPK floor/wall DFFs.
It writes a fresh diagnostic directory containing geometry.json and source.json.
Each triangle retains its atomic/material/triangle identifiers and all nine
float32 vertex words. No new DFF parser or collision algorithm is implemented.
The report is never loaded by the game or used as a runtime asset/cache.

```text
pal4_navigation_geometry_probe GAMEDATA WORLD SCENE NEW_OUTPUT
```

Q01 exports 3490 floor and 1776 wall triangles, matching the actual loaded scene
inventory. All vertex words decode to finite floats. Source reporting identifies
only Q01_floor.dff and Q01_wall.dff from original scenedata.cpk. The helper builds
on Linux and passes Android ARM64 syntax. See geometry-audit.json.

navigation-geometry/q01-routes.png is a top-down geometry visualization with
the two input trajectories. It identifies the second route as the eastern
spur, distinct from the central ground toward the cave. This is a planning
diagram, not a game screenshot or original/portable pixel comparison; it does
not establish walkability, collision equality or visual acceptance.

`approach-cave-waypoints.txt` / `sdl-approach3` uses separate turn and forward
segments. It stops at (-782.179199,60.7433929,-253.093994). Subsequent turns
change yaw but several forward segments leave the position unchanged. The
script reports no error; the first 1342 frames still exactly match the prior
bow checkpoint. This does not establish the rejecting movement layer.

The diagnostic now reuses PlayerFreeMovement::WriteReport in a separate
post-walk-movement.jsonl stream, recording requested/resolved displacement and
the existing floor-query stage/float words. The original navigation trace
schema is unchanged, and no diagnostic fields are written into game state.
`approach-cave-north.txt` attempts a northern detour with these observations.

`sdl-approach4` completes 2963 post-walk frames with all 1342 parsed bow-prefix
records exactly equal to the prior capture. The northern detour is also deflected toward
(-782,61,-253); it does not reach the cave. The separate movement trace proves
nonzero requested displacement is changed to zero by SceneCollision::Resolve,
followed by an accepted floor/position stage with unchanged position words.
Thus this particular stop occurs in collision resolution, not lost direction
input or a rejected floor probe. `collision-stop-audit.json` retains the first
such frame, complete stage words, count and actual endpoint.

This does not prove the collider is incorrect. The exact stage/object must be
isolated and compared with the original/matching SDK before changing collision
behavior. SceneCollision currently has older flattened triangle sphere/line
query adapters distinct from the strictly verified immutable LINE/BOX layer;
their presence is a fidelity gap, not authorization for a wider private SDK
rewrite. Geometry visualization alone cannot resolve that gap.

Follow-up [static-wall/SDK isolation](WALL_COLLISION_ISOLATION.md) reproduces six
captured corrections with Atomic 0 alone. Four zero outputs agree with the SDK;
two earlier wall corrections differ. The stopping point is not a proven port
defect. The new evidence supersedes any interpretation that collision zeroing
by itself establishes an incorrect wall or input failure.
