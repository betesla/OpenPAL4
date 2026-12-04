# Combat Start Owner

`CombatStartOwner` is a production `ICombatSystemStartServices` implementation
for the model-creation part of `CombatSystemStart`. It reads the same
state-owned XML through `ChapterCombatRequestConfig`, then creates monsters and
players through `CombatActorStart`, `CombatRoster`, `CombatActorRegistry`, and
the existing model pool. It does not add a second request parser, roster sort,
actor identity space, or model factory.

The host still supplies the existing system/UI/world/ready service owner,
prepared original `PlayerRoster`, original combat records, model lifecycle and
world activation/render owners, script event router, live scheduling context,
actor entry services, actor retirement services, and
`CombatActorRenderBindingFactory`. The factory must return the shared native
animation and root consumers before `ActorPlayback` is constructed. The pool
retains them with cached models, and formation changes update the native root
through that consumer. `ICombatActorStartServicesFactory` creates the stat,
skill, alive and actor-entry chain after the shared manager/stage exist; it also
retires those actor event owners while model identities are still registered.
The service chain is destroyed only after roster model destruction. The renderer
world owner prepares the leased BSP before model creation and releases its GPU
world only after scene membership detaches. `CommitReady` is forwarded to the
host; creation of portable models alone never marks Combat ready.

World/model teardown is bound into `CombatRuntimeOwner` through the typed
`ICombatStartSessionLifecycle` capability. After the original Leave operations
complete, `RetireAfterLeave` requires an empty stage and scheduler, closes the
real world/model callbacks, releases the renderer's world binding, asks the
actor owner to retire stat/skill/event state, releases manager actor leases,
clears the shared roster and model pool, and only then permits
`CombatWorldResources` to release its lease. A callback
failure preserves the remaining owners for a retry through
`CombatRuntimeOwner::ReleaseWorldResources`. Registry borrow counts are checked
before retirement, so outstanding external actor owners are rejected.

The actor retirement provider must be idempotent per actor. Its retirement
preparation cleans all model skill collections and cross-actor contexts before
the borrow check; it reports its remaining per-actor leases for that check.
It then removes stat/event state while the registry/model identity
is still valid. Leave-stage and scheduled-action cleanup remain the
responsibility of the real gameplay event path; this owner rejects teardown
while either remains live. Failed Start rollback also remains distinct from
successful Leave and must not be reported as a completed battle.

For the controlled request at
`H:/PAL4/artifacts/switch-librw-test-20261110/maze-real-mpg123-036/actual-combat-request.xml`,
the owner consumes `CombatScene="combatWorld"`, `CombatArea="M01"`, and both
`MonsterId=2501` children in their original order. This owner contract does not
claim that all required production actor-entry, effect, UI, camera, renderer,
input, and ready-tail providers are bound in the normal NewGame route. The
current route still must be verified through the actual registered Combat
state before describing the battle as playable.

The added positive Start-owner integration test parses that XML and the
original M01 database/assets, verifies two independently registered Monster
2501 models, the active original Player, identity with the already-leased M01
BSP, scene membership and root placement. Its test actor-render binding samples
the original animation data through the pre-bound consumer. The fixture throws
at `CommitReady` because the real ready-tail owner is not supplied; this is
model-creation evidence, not a successful battle. The test uses the real
`CombatPlayerHandModels` owner and an SDL offscreen librw backend to load and
own the Player's original weapon renderer child. Run it with
`SDL_VIDEODRIVER=offscreen`. On any failure, the fixture retires stage
membership, actor/model owners, world resources, and the assigned request before
rethrowing the original assertion; cleanup errors report both failures. The
captured duplicate Monster position 1 follows the shared creation policy:
`CombatMonsterCreation` defers the second entry to slot 6, and the extended
actor callback assigns it the first free stage slot, yielding final slots 1 and
0. The test checks both resolved creation positions and final stage positions.
