# Combat action-end outcome

`CombatActionEndOwner` subscribes to the original mode-2 `ae_end_action`
event and invokes shared 57B5E0 and 57B9B0 using the live full Player and
Monster rosters, actual actor states and action progress. It preserves the
original two-check latch and clears that latch on mode-3 `combat_prepare`.
When the shared callback produces an outcome, the owner publishes its actual
one-word `combat_over` record in the System memory domain.

The original-data battle driver retains this owner and the Monster AI owners
through the battle, advances the real manager and task queue, and sends Player
attack commands only after the shared Player-ready callback. It records misses
as normal outcomes and returns only a real `combat_over` value. It does not
itself implement the 57A920 result presentation, rewards or EndSequence;
those consumers must be attached by the real host. The driver uses the shared
attack command action, but does not synthesize a physical keyboard event.

The shared outcome query and callback tests pass in isolated builds. Full
original-data battle and host outcome integration remain unverified.
