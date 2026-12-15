# Native both-roster SystemManager services

2026-12-05 Vulkan handoff wiring. The shared player now connects the same two
SystemManager action events as the original. `ae_start_action` runs the
528700 state transition, and `ae_end_action` runs the 528730 readiness check.
When another actor becomes ready during an attack, 527F00 pauses dispatch
until the roster is ready again. EndAttack publishes `ae_end_action` after
its return-to-formation tasks complete. Action-bar rates and selection order
still use the existing SystemManager implementation.

2026-10-17. NativeCombatSystemServices now connects the existing native
SystemManager to the actual Player and Monster managers. This is reusable
scheduling composition, not a production Combat state dispatcher.

## Original evidence

Live IDA and ownership classification covered527CE0/527FF0/528500/528640/
5286D0/529700, followed by575460/5EAC60/562ED0/52E280. Existing game-side
algorithms remain active; no third-party private implementation was added.

- 528500 first tests each action facet's state1, then searches the actual Player
 stage list and Monster stage list for at least one ready actor in each.
- 5EAC60 reads the event's first word, the action facet.562ED0 maps nonnull facet
 to actor by subtracting716.52E280 checks actor828 states1/2/5 and health!=3.
- 528700 stores3 at CombatSystem508 for a ready actor's start-action event.
- 575460 reads mode byte516, distinct from cold-initialization byte517.
- 5280D0 uses original formula indices24/25, real RNG, rate-sorted progress and
 actor804 group1/2 advantage. Existing SystemManagerAoE remains the algorithm.

IDA names for528500/527FF0/5286D0/528700 now identify the ready check and
joined/state/start-action callbacks, with comments documenting the real offsets.

## Composition

The new adapter borrows stable520-byte CombatSystem storage, both managers,
exactly one existing skill runtime for every Player, initialized SkillSystem,
original formula catalog, actor-specific turn resolver and an explicit
global-system callback. The legacy single-service overload remains for scoped
fixtures; production binds one modeled runtime per actual actor.
Duplicate/missing Player bindings reject during construction. Monster skills and
turn dispatch use the actual Monster manager; Player dispatch uses the existing
native skill runtime. Progress preparation/rate/SET/readiness reuse the existing
actor adapters. No duplicate ATB or turn engine was introduced.

A host token map routes each iterator to its concrete native manager. Their
existing cursor guards protect stage membership; the shared readiness algorithm
releases both cursors on success, early return and exceptions. The adapter's
remaining iterator tokens release at destruction, so both borrowed managers must
outlive it. The native SystemManager must retire before services and actors.
Manager-local writes/reset/deactivation/release stay in the native owner; accidental
calls into the service side reject rather than pretending to implement them.

NativeCombatSystemImage exposes State508, Mode516 and the borrowed SystemManager
slot396. Manager construction optionally publishes to396 after successful native
construction, rejects duplicate publication before subscriptions, and clears it
on Close. These operations do not set cold517 or install a state dispatcher.
Events must reference live manager-owned actor facets.

## Original-resource verification

Evidence prefix H:/PAL4/objs/M12-both-roster-20261017-:

- final build4 application succeeds; build3 relinks SDK actor target; build1
 constructs the new native module and standalone SystemManager target.
- manager1 passes all existing native13-subscription/ATB/state/cleanup cases.
- sdk1 passes the original resource animation/motion/Monster/action/death suite.
- probes1 runs three serial hidden/muted/nonactivating startup probes. All match
 exact expected exit1/errors; cave includes the new both-roster marker.

The cave probe uses2 original Player copies, actual inventory/stat/skill adapters
and a real Monster2579 with loaded child resources. Stage-entry events are
explicit protocol fixtures; they populate both real native manager stage lists
and the real SystemManager13-event subscription set. It verifies:

- empty stage readiness rejects; actual2/1 stage rosters satisfy readiness;
- Player iterator order, mutation guards and foreign/retired token rejection;
- real formula24/25/RNG combat_prepare distribution and group1 advantage;
- actual Player538040 turn selected by the native scheduler (counter0->1);
- start/end-action events change actual state508 from2->3->2;
- nonready state removes its facet; revival prepares progress and appends the tail;
- duplicate joins do not duplicate scheduling entries;
- global-service callback failure recovers without breaking owner guards;
- forced invalid Monster property during readiness releases both actual cursors;
- subscriptions, skill routing and both manager/model owners retire; cold517=0.

The test confirms scheduling wiring over the exercised resources. Its selected
Player is childless; model/death/scene turn branches deliberately have explicit
unbound failures. It does not prove active modeled Player/Monster turn execution,
UI action selection or a complete battle. The managed-roster follow-up now uses
one shared registry for both managers and verifies original7045 cross-roster
effects, domain mismatch rejection and independent Monster retirement. See
`combat_managed_rosters_native.md` for current evidence.

## Production gap

The application now constructs NativeCombatSystemServices and the real native
SystemManager at396 before Player EnterStage. Actual2 Players/3 Monsters each
have their own NativeCombatActorTurnRuntime, borrowing their model/cache and the
real Combat world geometry queue. The resolver validates roster identity. The
explicit global callback requires the already owned native Game to remain live.
Thirteen actual subscriptions receive the original Player stage events, yielding
two scheduling facets. Request/final retirement closes the manager, services and
turn bindings before actor/skill/model/world dependencies.

Evidence H:/PAL4/objs/M12-production-system-manager-20261017-: build2 succeeds;
manager1 passes the standalone native suite. probes1 verifies three serial
hidden/muted startup boundaries. cave-final additionally selects two actual
Player turns through distinct service instances: the second Player's50-turn
branch reads only its own mode service; resolver failure precedes counter
mutation. It also verifies member396 publication, duplicate rejection and clear.
Production marker: member396 subscriptions=13 turn_actors=5 staged_objects=2.

Death action/queue bindings remain required before executing production fatal
turns; no fake queue is supplied. Full CombatSystem construction/acquisition and
frame dispatch remain incomplete. Cave still stops at the explicit unbound
singleton factory inside numeric5404B0, before first Monster stage join.
UI/actions/outcome and Scene return remain incomplete.
No playable battle or full-game completion is claimed.

The paired M13 reserve scheduling stall exposes construction/subscription order:
original533950 stage insertion precedes527FF0 readiness, while early native owner
construction reversed same-mode callbacks. Player subscriptions now rebind before
stage creation; the actual SystemManager four-role resource red/green proves
pause/resume without a synthetic refresh. See ../package/native_combat_player_manager.md
