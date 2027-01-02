# Chapter Combat model lifecycle

`ChapterCombatModelLifecycle` borrows the actual Chapter Combat system and
`CombatSceneRender`. Both owners must outlive the lifecycle and model pool.
The pool constructs each original Actor and its renderer through
`CreateActorRenderConsumers`; the lifecycle rejects an absent or detached
native animation producer.

## Player costumes between battles

The platform can survive Q06's `giAllPlayerGarb2()`, the later per-actor
`giPlayerGarb1(index)` calls and party changes. `CombatRoster::PlayerBinding`
therefore retains only stat and cache-activation services, never a model ID.
Both normal and quick Start resolve the slot's live `RA_MODEL` **after**
source preparation for each battle. `CombatPlayerModel` still compares that
request with the separately copied combat Role. Do not derive both sides of
the check from the same record or substitute the original database model.

Run `pal4_combat_actor_start_contract <gamedata>` to exercise one set of
bindings through 101/103/106 → 102/104/107 → 101/104/106 → 101/103/106.
The normal path reuses a model pool and checks the activated playback and
geometry; quick combat copies the same current roles without model children.

For Lingsha, play T06 (无影连剑诀, stunt 5512) at all four steps. The
retail 104 AMF is the five-effect prefix of 103's file, with a different
record count and no ATK through ATK8. The AMD files match. Combat playback
uses the complete event track from the same archive only when **both**
sizes and legacy CRCs match the known pair. This is a data compatibility
fix, not a new damage rule. Keep 104's own animation, geometry and AMD;
do not inject damage on a timer, change quick combat, or override patched
event tracks. The test checks all five effects and eight hits in order.

For a damage check, M13/1 story 90500 (`func2002`) selects M13A with
one 2589 and five 2600s. Both use timeline portrait `b11`. In an isolated
actor and skill replay, feed each attack message to the original 7412
handler, observing HP changes and `MonsterHpDec` separately. With the same
test party and seed 37, 104 previously produced no attack messages. After
repair, both 103 and 104 produced eight decreases and eight numbers on
either target (2589: 25000 → 23400; 2600: 20000 → 19040). These values
describe the test party, not a fixed damage formula. A portrait alone
cannot distinguish the two enemies or identify the player's selected move.

## Delayed progress after substitution

A replacement retires the outgoing player's motion binding, not its roster
identity. An action-end callback can still request progress for that player.
Resolve the registered facet first and let `MovedAtActionSequence` check the
live slot (property 82) before touching motion or the scheduler. A reserve
must neither advance nor emit an event for the player now in that slot.
For a valid slot, the write still requires a motion binding; `StartTurn`
also requires one. Do not turn a missing live binding into a silent skip.

Reviving a reserve still updates its properties but must not put it back
on the turn list. Only a stage join makes it eligible again.
`pal4_combat_actor_start_contract` swaps a player out and back, delivers
revival and late progress, and checks the scheduler count, progress events
and both missing-binding errors. For a frame-level replay, use M12/1
`m12-05-01` (one 2714 in slot 1), three players and one reserve. After
replacing and reviving the second player, the next frame should advance
four actors, not five.

## Model pool

The pool resets the playback and original CPU material before calling
`InitializeFrame`. The lifecycle applies that material to the same renderer
and resets its canonical resource transform using the shared
`GameResourceFrameView::ResetClumpTransform` implementation. Combat inactive
state comes from the actual system frame. The child model disables its camera
before the camera callback; scene detachment and hand deactivation occur in the
pool or Player cache before the deactivation callback. The lifecycle validates
the renderer identity and scene detachment at those boundaries. Nonempty
camera resources remain subject to `CombatModelCamera`'s existing rejection.

The original M01 librw scene integration fixture now uses this owner and checks
the system inactive field along with its existing actor and transform checks.
The implementation and revised original-data fixture passed the linked HOST
run described below. This is not a complete production
Combat assembly or device performance result.

The first HOST run reached `ResetClumpTransform` and failed because the pose
adapter did not provide the original per-mode Atomic bounds callbacks. The
adapter now requests actual librw box and sphere traversals separately, using
the same shared Atomic algorithms as full resource bounds initialization. A
fixture compares these results bitwise before and after root movement. This
repair has passed syntax checks. The subsequent HOST original-M01 run passed
on 2026-11-12, including actual canonical position/rotation/scale, resource
updates, controlled rendering failure with completed-frame discard, model
detach/rejoin, and full cleanup. It reported 9 native pose events, 6 canonical
position calls, 2 canonical rotation calls and 3,199 actor-difference pixels.
Evidence: `H:/PAL4/artifacts/combat-mainline-20261111/model-lifecycle-canonical-native-root-20261112.log`;
world/actor/absolute-RGB captures are in `model-lifecycle-canonical-native-20261112/`.
The independent outer-frame failure-cleanup contract also passed
(`frame-owner-discard-native-root-20261112.log`). These checks cover the
production model owner in a controlled HOST composition, not normal application
encounters, device performance, or visual equivalence with the original PC game.
