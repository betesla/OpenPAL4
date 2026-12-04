# Combat actor identities

`CombatActorRegistry` replaces native event payload pointers with logical IDs
that resolve to the actual `CombatMonsterModel` / `CombatPlayerModel` owners.
The registry borrows those models, owns only the mapping, and shares one domain
between every roster and router consumer in a Combat runtime. It does not map
an invented x86 actor image or reuse Scene Player identities.

Register when publishing a real model, unregister before destroying it, and
retire event subscriptions and stage/scene memberships first. IDs increase
within this registry's lifetime and are never reused after removal. Duplicate
model registration, unknown IDs and wrong model kinds throw. A registry must
outlive its borrowers; separate registry lifetimes are separate event domains.
`Retain` returns a movable RAII lease tied to the actual registered owner.
Unregister rejects outstanding leases; stage duplicates retain independently,
checked-out Monster children retain until successful return, and Player caches
retain until successful Close. `BorrowCount` reads those leases for retirement
preflight; it is not a second actor image or a substitute for membership.
Registry destruction with live leases terminates rather than invalidating them.

The pointer-free `NativeScriptEventRouter` implementation is reused directly
from `native/package`, including original mode ordering and removal during
dispatch. No second private event algorithm is introduced. The registry is a
portable identity adapter; original registration/dispatch evidence remains in
the existing native event-router and Monster-manager documentation.

The original-resource contract constructs actual Player1001 and Monster2500/
2501 models. It checks typed/reverse lookup, duplicates, retirement, non-reuse,
and actual router payload resolution/rejection after retirement. It does not
prove skills, model refresh, world membership, Combat Entry, or a playable
battle. Source state for those operations must still come from their real owners.
