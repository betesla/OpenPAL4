# Combat Magic cast effect

`CombatCastMagicEffect` adapts shared 558E30 `CastMagicTask` to registered
Combat actor identities. Its record can be read directly from the original
Magic database row. The real caller supplies actor notifications, MP writes,
formula and stage access, dodge resolution and actor virtual calls. Source and
target leases remain held until `Close`.

`Prepare` performs the original target notification and MP deduction once.
`Impact` and `ImpactTarget` perform the shared group or single-target cast
logic; they must be called by the actual MagicActionTask effect event owner.
They do not interpret animation completion as an impact or GOM completion.
An independently linked test verifies group ordering, original virtual-call
arguments, MP deduction, scale and lease cleanup. Shared CastMagicTask tests
also pass.

This is not a complete Magic action factory. CastMagicSequence parent/GOM
children, animation and effect-slot ownership, actual Skill trigger services,
effect-end routing and completion/EndAction remain to be connected and tested
against original M01 data.
