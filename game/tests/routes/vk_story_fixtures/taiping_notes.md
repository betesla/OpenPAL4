# M02 to Taiping candidate

This is an input-only candidate, not a passed playthrough. The two waypoint
files sample shortest paths in the original floor triangle adjacency snapshots
`H:/PAL4/objs/runs/m01-shadow496/m02-navigation27200.json` and
`m02-3-navigation27237.json`. Sampling skips triangles, and the result has not
been checked against walls, moving monsters, or actual VK movement. A stalled or
blocked route is a failure, never evidence of a completed transition.

At story 20200, original `LinkObj01` dispatches `func1001` to M02/3. The old
paired original run used a private placement on a real floor triangle, followed
by Space; it did not establish a natural approach. The M02/3 original event
`ev_M02_3_1` dispatches `func1004` to Q02, with its observed volume at
x=-404..-379 and z=-1427..-1274. Movement must actually enter it.

Use `--test-taiping-waypoints game/tests/routes/vk_story_fixtures/taiping_travel` with a hidden
private save or the existing departure driver. The driver consumes live object
selection and dispatches normal movement/confirm, records `m02_3_arrived`, and
finishes only after Q02 story 20300 has returned control. Use `--test-seconds`
for a bounded run. `--test-stop-story 20300 --test-export-slot N` can publish
an unoccupied slot when the shared safe-save gate accepts the final state.

The optional `--test-taiping-near-transitions` is a private test acceleration,
not natural walking: it grounds and relocates the player near each transition,
then still sends normal input. It requires a private root and bounded timeout;
the before/requested/grounded positions are logged. At M02/3 it starts at
(-480,-673.5802,-1340), outside the entrance footprint, and walks across toward
(-360,-1340). The Windows VK quick replay crossed both transitions, completed
the entry cutscene, regained control at 20300, and exported a private
continuation save. The long waypoint-only route still needs a gameplay replay.
