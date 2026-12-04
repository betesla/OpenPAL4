# PALGameIV state owner

`ChapterStateRegistry` owns the registered host state references and logical
list nodes. Registration and lookup call shared `PalGameIVStateRegistry`;
transitions call shared `PalGameIVStateTransition`, retaining original target
lookup, previous Leave, cursor, log, Entry, current-state write and timestamp
order. The host must supply actual cursor, logging, clock and GameState owners.
State IDs must remain stable for the entire registration. A failed target Entry
after a successful Leave faults the router so the old state cannot update as if
still active. A faulted active state can execute its actual `LeaveFaulted` before
shutdown; state-specific partial Entry cleanup remains the host's obligation.
`LeaveFaulted` asks the actual state whether Leave remains due, so a failed
target Entry never repeats the previous successful Leave. Combat faults also
block shutdown until `AcknowledgeFaultCleanup` verifies that world resources
are released and the host confirms its partial UI/camera/actor cleanup.

`ChapterCombatState` is a real registered state adapter and readiness verifier.
Register a shared instance, call `Prepare` with its returned generation,
construct `CombatRuntimeOwner` with that verifier and bind it before routing.
Preparation and every Combat callback validate the exact registered adapter,
generation and host-provided real service readiness. Keep an external shared
reference to the adapter and its host until after `Shutdown`, owner `Retire`,
and adapter `Unbind`. `Shutdown` rejects state owners reporting they cannot
retire and uses the shared list cleanup. It releases the registry's shared
references; the host's shared references retain their actual C++ owners until
their consumers are retired.

The registry permits a synchronous transition during state Update. The Combat
lifecycle bridge still restricts Leave to its real transition callback window;
the registry does not relax that gate. This module is not yet created or routed
by ChapterHost. UI, camera, state update, game-state fields, scene owners and
Combat services must be real before it can be connected. Fixture tests check
registration, generations, missing services, failure and synchronous transition;
the optional original-resource owner test exercises a registered state 1 -> 3
-> 1 path with real request XML, CombatWorld and translator CPKs, but controlled
platform callbacks. Neither test proves a playable battle.
