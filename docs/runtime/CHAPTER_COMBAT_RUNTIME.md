# Chapter Combat request runtime

`ChapterCombatRuntime` implements the handoff host using required callbacks for
the live state registry, floor arena lookup, CombatSystem property 110 and the
synchronous state router. The router must enter the registered state 3 owner;
its `AssignRequest` service calls `AssignRequest(handle)` on this runtime, and
the Combat owner request resolver returns `AssignedRequest()`. XML consumers
resolve handles through `Resolve`. The temporary and state-owned documents are
separate deep copies; neither handle encodes a native pointer. Clear the
assigned copy after Leave and after consumers have stopped. A failed Entry can
leave an assigned copy that must also be cleared after its partial side effects
have been handled.

This is an integration boundary, not a playable battle. Real state registry,
floor lookup, CombatSystem property storage and router callbacks are required,
as are the platform services listed in `COMBAT_STATE_LIFECYCLE.md`. The request
runtime, config reader and shared monster creation algorithm are owned by
`pal4_portable_combat_request`, used by both Scene and Combat without duplicating
source or making Combat depend on the whole arena module. Linux and Android
contracts cover this composition. It is not wired into ChapterHost or a real
Combat state router.

`CombatRuntimeOwner` can borrow this runtime directly. Its Entry deep-copies
the temporary dispatch XML here; Start reads child count and attributes from
the assigned copy. The temporary handle expires when dispatch returns, while
the assigned copy survives until explicit post-Leave cleanup. Platform UI,
camera, actor creation and readiness remain required.
