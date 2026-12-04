# Combat actor activity queues

`CombatActorRenderables` owns a shared `AnimationEventQueue` for each actual
first-roster Player and Monster. It retains each registry actor while its
queue exists. Call `SynchronizeRoster` immediately after each insertion and
before actor startup, so producers can add initialization activities. Close
the owner before roster retirement. Add, update, render, synchronization and
close reject reentry; roster removal or reordering while queues exist rejects.

Render uses shared `ActorManagerUpdate::UpdateRenderables` and the shared
queue dispatch, preserving Player-before-Monster order and passing the render
context unchanged. The activity implementation and its records must use the
same `ObjectMemory` and outlive the queues. The adapter does not create UI
activities. `ChapterCombatActorVisuals` supplies a CEGUI overlay runtime and
the shared original-vtable activity dispatch using the same ObjectMemory; it
loads the original Combat number fonts and requires the caller to load the
imagesets used by image activities. The existing console visual owner has
private storage and is not a compatible replacement for this provider.

`combat_actor_renderables_fixture.cpp` exercises real roster identities with
controlled activities and checks dispatch order, context and queue lifetime.
It and the adapter pass strict syntax checks. It has not yet been linked or
run. Production actor-start creation, activity producers, render/update phase
and retirement still need to be wired to this owner; this does not establish
that actor overlays or the Combat geometry queue render in the application.
`ChapterCombatActorVisualEvents` composes these owners and subscribes to typed
Monster stat changes plus typed miss and counter events. It reads
actual model positions, adds the original 80-unit height, projects with the
actual synchronized librw camera and applies a required caller-owned UI
coordinate transform. Player stat-change and SkillExecution immunity event
ownership are not yet bound.
The provider and composition have passed strict syntax checking only, not a
GPU test. Production still needs to construct it at the actor-start boundary,
provide the live UI transform, and invoke update, render and close in order.
`combat_actor_visuals_gpu_fixture.cpp` is an unrun original-M01 contract: it
uses typed Monster HP and miss events in separate captures, saves baseline,
number and image frames with absolute RGB differences, and restores HP. It
borrows the actual event owner, waits for the first activity to finish before
the second capture, and requires the initialized Combat camera and live CEGUI
session in the same graphics context.
