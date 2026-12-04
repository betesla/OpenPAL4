# Portable monster collision callbacks

`MonsterCollisionCallbacks` routes the registered manager `+0x6d4` callback
through shared `MonsterCombatParameterCallback::Process` (0x5a9530); other
callbacks are forwarded to the caller's EVF handler. Leave for the monster
callback has the original return-one behavior. The adapter's small 32-bit
addresses are private logical handles, not converted host pointers.

The caller supplies real scene registration, movement, state, script,
collection and encounter services. The scratch `IMonsterCombatHandoffServices`
must have a separate document owner from the combat handoff: 0x5a9530 retains
its temporary document while it invokes combat. Scene, players, controller and
all borrowed services must outlive the dispatcher; callbacks are single-threaded
and may not reenter. Registration must use exactly the scene manager identities.

The focused Linux and Android emulator contracts pass with original M01/1
actors and player resources. A controlled sphere query intersects transformed
original DFF triangles through `MonsterSceneCollision` and `SceneCollision`,
routes one enter through the callback, invokes the real `MonsterSceneGameplay`
collector, and observes one leave and complete unregistration. The callback's
movement write invokes the real collision traversal interruption. The sphere
position is selected by the test, not produced by player movement; game-state
clearing and combat entry are controlled test boundaries, not gameplay proof.

The untouched actor produced world mode 1 and no script initialization. A
separate case replaces the source script attribute with a controlled value and
checks interpreter dispatch, release, cleanup and combat entry using a test
script service. Real script execution, the empty-position script return branch,
broader orientation cases, production ChapterHost composition and combat-state
integration remain unverified; this module alone does not justify opening the
gameplay gate.
