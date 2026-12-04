# Chapter Combat script routing

ChapterHost now routes system IDs 92..96, 218 and 230 from its actual GameServices
to ChapterCombatScripts. These are AddCombatMonster, configuration, BGM, camera,
StartCombat, ground camera and VIP monster. This is required for M01's scripted
battles, but does not supply the missing populated-maze/Combat state composition.

## Shared PC code and ownership

The portable request library directly compiles the existing PC implementations:
ScriptCommandQueue, ScriptCombatConfig, ScriptCombatVipMonster, ScriptCombatStarter
and NativeScriptCombatConfig. The last class uses standard C++ storage and logical
addresses, with no Windows/SDK dependency. No second queue/configuration algorithm
or replacement battle loop was introduced. The new code adapts ScriptRequest
values and the existing IMonsterCombatHandoffServices document/state boundary.

The process-owned queue/configuration remains with ChapterHost across scene and
NewGame service-chain reconstruction. StopGame unbinds the borrowed handoff before
retiring its consumers; it does not fabricate a battle result or clear pending
records. The actual registered Combat composition must bind a live handoff and
use Configuration() as its same configuration owner. No production Combat owner
is bound by this change; nonempty Start requests explicitly fail while unbound.

## System configuration tail lifecycle

`ChapterApplicationStates::BindCombatConfigurationOwner` accepts the actual
platform `ICombatConfigurationState` tail when one exists. The binding seeds
that owner from the persistent script snapshot and routes property 110 through
the same `NativeScriptCombatConfig`. `UnbindCombatConfigurationOwner` checks
owner identity and copies the live tail snapshot back before release; application
shutdown performs the same unbind while the borrowed owner is still required to
be alive. Callers must unbind before retiring the platform System storage.

The tail is optional. With no platform tail, property 110 stays in the persistent
script configuration; it does not bind the Combat runtime or make state 3 ready.
`ValidateCombatServices` still requires the readiness verifier to accept all six
actual cold/start/scene/frame/render/update providers. Current portable
Android/Switch compositions do not yet provide the complete Combat service set,
so configuration binding alone does not enable the state or make a battle
request succeed.

Original 5D44A0 creates CombatParam only for a nonempty queue, writes
CombatScene=CombatWorld and CombatArea=the script argument, appends each pending
monster in source order, synchronously enters state3, then clears the queue and
destroys the temporary document. The adapter calls that unchanged shared sequence.
Failed Entry preserves pending records and releases the document. Both never-
allocated and retained-capacity empty queues return without requiring a state.

Entry callbacks may configure Combat or append pending records, as with the PC's
separate configuration/executor owners. A successful outer Start clears records
only after Entry returns, including those appended during Entry. Replacing a
borrowed handoff during invocation and overlapping temporary documents reject.

## Verification

Evidence root: H:/PAL4/artifacts/switch-chapter-combat-scripts-20261110/.
Original identity is recorded in original-byte-proof.json: seven complete
functions (2320 bytes) from active IDA match the canonical PAL4.exe on disk,
SHA256 9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3.
The original reference process was not input, advanced, restarted or modified.
This is byte identity supporting the reused code, not original-machine execution.

Explicit test target: pal4_chapter_combat_scripts_contract. With no arguments,
it checks the actual GameServices route, default/config/text/VIP semantics,
M01's requests (2579/1, 2580/0, 2580/2), typed original request properties,
synchronous dispatch/deep-copy, failed Entry/retry, allowed callback mutation,
overlapping-document rejection and empty/malformed requests. A diagnostic VM
source exercises the same real API catalog; no generated script is shipped.

With ORIGINAL_GAMEDATA FRESH_OUTPUT arguments, it additionally initializes actual
ChapterHost NewGame twice from original CPKs and verifies its production route
uses the same persistent configuration owner. It does not advance to a battle.
The handoff dependency in the controlled request test assigns XML through the
real ChapterCombatRuntime; its state/Entry callback is a fixture, not registered
CombatRuntimeOwner or a playable battle. See final-audit.json for final runs.

The existing M01 load guard remains. Remaining critical work is actual monster
scene composition, registered Combat state, world/actors, player operations,
results and return to maze. This change is not cave-entry, first-chapter, Switch
device, original-PC whole-flow or image acceptance. No UI migration or game
APK/NRO is part of this change.

Final execution: Linux and Android x86_64 emulator both pass the request/VM
contract and actual original-CPK NewGame startup mode. Android ARM64 syntax
passes seven production sources plus the diagnostic; Switch devkit syntax
passes those seven production sources. After the callback-mutation correction,
the two affected Android sources and one Switch source were checked again.
These are syntax checks and native diagnostic execution, not Switch hardware
or Android ARM64 device acceptance. The final Android ELF is read-back hash
verified and its dynamic dependencies contain no original Windows DLL.
