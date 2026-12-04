# Chapter Combat model lifecycle

`ChapterCombatModelLifecycle` borrows the actual Chapter Combat system and
`CombatSceneRender`. Both owners must outlive the lifecycle and model pool.
The pool constructs each original Actor and its renderer through
`CreateActorRenderConsumers`; the lifecycle rejects an absent or detached
native animation producer.

The pool resets the playback and original CPU material before calling
`InitializeFrame`. The lifecycle applies that material to the same renderer
and resets its canonical resource transform using the shared
`GameResourceFrameView::ResetClumpTransform` implementation. Combat inactive
state comes from the actual system frame. The child model disables its camera
before the camera callback; scene detachment and hand deactivation occur in the
pool or Player cache before the deactivation callback. The lifecycle validates
the renderer identity and scene detachment at those boundaries. Nonempty
camera resources remain subject to `CombatModelCamera`'s existing rejection.

The original M01 librw scene integration fixture now uses this owner and checks
the system inactive field along with its existing actor and transform checks.
The implementation and revised original-data fixture passed the linked HOST
run described below. This is not a complete production
Combat assembly or device performance result.

The first HOST run reached `ResetClumpTransform` and failed because the pose
adapter did not provide the original per-mode Atomic bounds callbacks. The
adapter now requests actual librw box and sphere traversals separately, using
the same shared Atomic algorithms as full resource bounds initialization. A
fixture compares these results bitwise before and after root movement. This
repair has passed syntax checks. The subsequent HOST original-M01 run passed
on 2026-11-12, including actual canonical position/rotation/scale, resource
updates, controlled rendering failure with completed-frame discard, model
detach/rejoin, and full cleanup. It reported 9 native pose events, 6 canonical
position calls, 2 canonical rotation calls and 3,199 actor-difference pixels.
Evidence: `H:/PAL4/artifacts/combat-mainline-20261111/model-lifecycle-canonical-native-root-20261112.log`;
world/actor/absolute-RGB captures are in `model-lifecycle-canonical-native-20261112/`.
The independent outer-frame failure-cleanup contract also passed
(`frame-owner-discard-native-root-20261112.log`). These checks cover the
production model owner in a controlled HOST composition, not normal application
encounters, device performance, or visual equivalence with the original PC game.
