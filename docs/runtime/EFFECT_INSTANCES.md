# Repeated effect templates and independent instances

2026-11-10: the portable Dialog adapter conflated a template property with an
instance token. Original H_080 has four ObjectList records (tdt,tdt,tdt2,tdt2).
Name resolution correctly found the same template for each pair, but activation
returned the first instance twice, violating record ownership before task startup.

Original629BC0 resolves the name for every record, invokes the creator and stores
the result at that record+16. Original63E610 calls the registered class factory
and configures the new object for each invocation. Both live bodies were reviewed;
the143-byte activation range matches the canonical PAL4.exe. This does not claim
original runtime or whole-frame equivalence.

The adapter now separates template tokens from instance tokens. A template
acquisition selects its next unoccupied matching ObjectList owner in the shared
activation traversal order. The existing per-record object creation, task target,
frame attachment, exact-reference validation and release are retained. Repeated
names do not share mutable object state. The shared algorithms are unchanged.

Linux and Android x86_64 H_080 tests activate four distinct Strip owners, execute
eight real shared tasks with independent color state, reset/cache/restart twice
(120 updates each), then release all owners. All three diagnostic outputs match
byte for byte. Existing portable playback/FLASH/cache/handle regression passes;
Switch and Android ARM64 effect_dialog.cpp syntax checks pass. No APK/NRO built.

Linux and Android controlled maze continuations both pass the former instruction989 boundary,
then stops at func2002 instruction1456: unbound service139. Composition, movement and dialogue receipts match byte for byte. Each renders4432 frames,
records26 dialogues/52 confirmations and2423 movement records. Battle has not
been requested. Service139 is the original giEffectPlayWithPlayer(string,int,int)
call, here HW_TH03.1,repeat1,player1. Existing shared ScriptEffectCallbacks already
implements this behavior; the next work is its portable creation-service binding.
It snapshots actor position rather than following the actor, and resetting its
temporary handle must not stop the newly created effect. See the PC native
script_effect_runtime_native.md implementation before adapting.

Evidence: H:/PAL4/artifacts/switch-effect-instances-20261110/.
This remains a controlled maze fixture, not normal-route, playable combat,
original-PC frame parity or Switch-device acceptance.

Service139 follow-up: [SCRIPT_WORLD_EFFECTS.md](SCRIPT_WORLD_EFFECTS.md). The
callback binding is implemented, but actual HW_TH03.1 still requires nested
EffectObject; instruction1456 is not accepted.
