# Skill execution ownership

`CombatSkillExecutionRouter` associates each live actor, context, or temporary
snapshot token with an explicitly bound callback owner. Duplicate registration,
unowned nonzero tokens, cross-owner dispatch, and unbinding an owner with live
tokens are rejected. Null arguments do not imply an owner; an all-null dispatch
requires an explicitly bound owner. The caller must retire tokens before its
owner is unbound.

The standalone router contract covers two owners and invalid operations.
`CombatSkillSystemOwner` resolves each dispatch through this router; the Combat
execution owner registers and retires its actors and temporary snapshots. The
original-data Combat execution contract passed with a second test provider
dispatching Skill17057 through the same interpreter, alongside the existing
Combat assertions. The subsequent active-call-stack unbind check and nested
provider test have not yet been rerun. A separate Scene Player executor now
implements the four recovered scalar callbacks against the live Player property
owner. Original Skill7605 passed on that owner while the Combat executor was
bound; see `H:/PAL4/artifacts/combat-mainline-20261111/ui-scene-skill-report-root.log`.
The skill collection and settlement integration remain pending.
