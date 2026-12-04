# Combat message actions

`CombatMessageActionOwner` provides a shared synchronous AMF and effect-message
lifecycle for a live Combat task. It borrows the System `ObjectMemory`, actor
registry and event router, retains the actor, requires the canonical actor
address at task `+60`, and calls the shared `CombatProcessMessageTask` start,
message, completion and stop algorithms. Playback, effect-slot ownership,
commands, animation completion and effect events are mandatory services; the
owner supplies no production fallback. A binding cannot be released while a
message callback is active.

The owning caller must keep the task image, service and actor alive and release
the binding before destroying them. `Stop` runs the original stop flow including
the five effect events; `Release` is for original completion paths that bypass
that flow and delegates actual effect destruction to `ReleaseEffects`.
`CombatAttackActions` has not yet migrated its physical message lifecycle to
this owner, and no reaction GOM task currently consumes it.

The focused reaction test now includes an original Player `z05` animation and
AMF check with controlled effect services. It verifies subscription lifetime,
message delivery, playback completion, release and the five stop-slot calls.
Root rebuilt and ran this contract against the original game data on
2026-11-11; it returned exit 0. The controlled effects do not establish real
effect-message or full battle behavior.
