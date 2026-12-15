# Interrupted Combat retirement

An application shutdown may interrupt an active Combat before its ordinary
Ending. `ChapterCombatFactory::Retire` detects a current state 3 with a live
CombatWorld or live battle and calls the platform's interrupted cleanup before
the ordinary state Leave. Faulted state and Ending failures use the same
cleanup. An already completed battle with no live world does not repeat it.

The cleanup closes the actual input callback and staged UI consumers, retires
battle borrowers and the game-object effect system, and runs the actual roster
retirement before state Leave releases the world lease. It does not dispatch a
battle result, victory, reward, or synthetic actor Leave. Failures propagate;
the existing ownership and fault-cleanup checks remain active.

The existing application-state contract checks
normal and faulted state Leave but does not construct the SDL live actor graph.
The original-save diagnostic run under
`H:/PAL4/artifacts/combat-mainline-20261111/departure-sdl-original11100-route-20261112/`
is retained as pre-fix evidence: an unexpected random request stopped the
driver while state 3 was active, and shutdown terminated. Re-run from the
same actual save and ordinary input with a bounded stop during active Combat;
verify real actor retirement, released world and input, no shutdown abort, and
the original diagnostic stop result. Separately verify a complete random
victory and Scene return still take their normal Ending path. Neither route
nor Switch acceptance follows from this document.

Root then ran `--test-stop-on-combat` from the same original F98 save and
ordinary waypoints. `departure-sdl-interrupt-contract-20261112` recorded real
phase1 and three staged actors, followed by Combat-to-Scene Leave and the
intended incomplete exit5, without abort or a first-runtime-error. The separate
`departure-sdl-random-handoff-route-20261112` completed three real victories,
Ending confirmations and Scene returns before the unrelated M01/2 UV load
boundary. These are HOST lifecycle checks, not Switch hardware acceptance.
