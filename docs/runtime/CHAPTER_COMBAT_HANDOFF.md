# Chapter combat request owner

`ChapterCombatHandoff` supplies the document and persistent state-name collection
used by `MonsterCombatHandoff`. The existing shared `GameCombatHandoff` remains
responsible for scene-state gating, encounter record/name consumption, mode
mapping, and cleanup. The document uses TinyXML and the shared
`CombatPropertyWriter`; its keys match `native_script_combat_start.cpp`.
The fourth world argument writes CombatSystem property 110, not an XML field.

The host must provide the live registry state, real floor-based arena lookup,
actual CombatSystem property 110 and a synchronous state-3 dispatcher. The
dispatcher must copy the request into its state-owned XML before returning;
the temporary request is destroyed by the existing shared handoff, including
when dispatch throws. `StateNames()` belongs to this owner and survives that
temporary request. It must outlive consumers of the transferred names.

No ChapterHost, CombatRuntimeOwner service, XML logical-handle registry or
state dispatcher is provided here. An adapter must create a valid logical handle
for the copied request and dispatch through the real registered Combat owner;
neither a pointer truncation nor a fabricated successful battle is valid.
The standalone contract uses controlled encounter values and an M01-shaped
resolver; it does not establish original M01 resource integration or playable
combat. The existing `monster_path_behavior_tests` exercise real M01 source
records and floor lookup separately with a fixture handoff service.

`ChapterCombatBootstrap` now owns the platform-neutral application lifecycle:
it requires an active Scene, verifies that the supplied factory bound the real
Combat runtime, and requires retirement to shut down application states before
closing the application. SDL adapts its existing UI session and concrete
application to this interface. Vulkan/RmlUi still needs real Combat UI, input,
renderer, audio and retirement factories; this lifecycle does not make a battle
playable. The new bootstrap contracts and existing SDL flow must be built and
run before claiming parity.

Combat graphics composition requests an `ICombatScreenCatalog` and real
`ICombatMatFxSessionServices` from `IChapterCombatGraphicsServices`; the SDL GL
provider constructs the existing librw implementations. Combat effect-camera
hosts are requested from the actual `RenderBackend` and must be non-null. The
Vulkan provider and RmlUi Combat application are not supplied by this boundary;
missing providers are errors, not successful no-op effects. The GL contract
exercises initialization and teardown through the provider interface.
