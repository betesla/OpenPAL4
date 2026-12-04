# Combat target command boundary

`CombatTargetCommandOwner` receives the typed Attack request and uses the
shared 53BB80 start, candidate filtering/refresh and 53C480 confirmation
algorithms. Candidates come from the opposing live `CombatStageEntry` list;
actor IDs are registry identities, and no host pointers are stored in the
four-word record. `Select` accepts only live, eligible opposing stage members.
The visual owner must update the actual selected-actor indicator.

Automatic and manually confirmed records reach shared 57C4B0 with the supplied
extended-event owner and `ICombatActionDispatchRuntime`. That runtime must
actually create both original Attack tasks, register one with the actor-manager
queue, assign the other as the actor-owned child, reset the action component,
and send stop-selection. The portable production task owner and its frame
scheduler do not yet exist; therefore this boundary does not establish attack
execution or playable Combat. `Cancel` currently only clears target selection;
original restart-UI and stop-selection behavior is still unbound.
