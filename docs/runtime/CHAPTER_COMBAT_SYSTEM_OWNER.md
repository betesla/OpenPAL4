# Chapter Combat System state owner

`ChapterCombatSystemOwner` creates a stable 520-byte logical System identity
through `CombatSystemLifecycle`. Its mapped image and `CombatSystemFrameState`
share the same storage at offsets 500 through 519. The scalar configuration,
request field initializer, and MatFX camera slot at +68 therefore operate on the
same identity used by frame consumers. Configuration text is owned as C++
strings and accessed through the configuration interface, not as VC6 strings.

Construction initializes the verified scalar defaults from 574FD0 and 579770.
The owner does not construct the world, translator, event handlers, collections,
or managers and is not by itself a cold or Start backend. Those dependencies must
be installed by their real owners before the session is operational. The owner
and its mapped image must outlive all borrowers. This is focused state coverage,
not evidence of an original-equivalent battle or full constructor lifecycle.

`ChapterCombatColdOwner` composes the actual skill singleton, a MatFX session,
and the original 23 console subscriptions on the shared script event router.
The console subscription slots live in the System's logical address space and
are retired when the owner is destroyed. The UI callback is mandatory and must
remain alive through unsubscription. The console animation queue and callback
implementations remain separate production dependencies; these subscriptions
alone do not make the Combat console complete. When passed to
`CombatRuntimeOwner`, its existing outer adapter owns the translation table;
standalone use of the cold owner can load the table itself. Graphics resources
must be destroyed while their rendering context is current.

The focused cold-owner contract passed with original game data on 2026-11-11:
it loads the original combat database and translator, constructs the SkillSystem,
registers and retires the 23 router subscriptions, and commits MatFX and the
cold byte against the mapped System. The MatFX service in this contract is a
test fixture, not a graphics-device test. Results and logs are in
`H:/PAL4/artifacts/combat-platform-contracts-20261111/`. This does not validate
the console animation queue, its UI callback implementations, or a complete
application battle. IDA confirms `57B8D0` consists of `retn 4`; its library
ownership classification remains pending.
