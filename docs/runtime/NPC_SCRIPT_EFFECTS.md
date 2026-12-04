# NPC Script Effects

`giEffectPlayWithNPC` is the original script API ID `-141` in
`game/ports/windows_rw/angelscript/game_api_signatures.json`. Native callbacks use the
negative ID convention; portable `ScriptCall` dispatch uses positive IDs, as
shown by the existing player effect route (`139`). The portable GameServices
owner therefore handles NPC effects as service `141`.

The shared `ScriptEffectCallbacks::CreateOnNpc` resolves a named NPC and passes
its position field (`object + 0xAC`) to `CreateAtAddress`. The native runtime
copies the three floats immediately before effect creation; the effect stays
at that creation position when the actor later moves. The portable route keeps
that snapshot behavior without exposing native addresses or synthetic actor
identities: `SceneNpcs::EffectPosition` returns an optional value by
case-sensitive name, and `CreateScriptEffectOnNpc` uses the shared coordinate
creation callback. A missing NPC is a no-op, matching the shared callback's
zero-object behavior. A missing scene/effect owner is an explicit error.

The contract coverage checks case-sensitive named lookup, current-position
snapshots, missing NPC behavior, effect placement that remains fixed after NPC
movement, and rejection when GameServices has no NPC effect owner. These
contracts passed on the HOST build, including the actual original H_078 effect
resource and its lifecycle. The named-NPC lookup contract also passed after
repairing a test resource fixture that lacked canonical actor initialization
and transform callbacks; no production initialization gate was weakened.
Evidence: `H:/PAL4/artifacts/combat-mainline-20261111/npc-script-effect-contract-20261112/result.json`.
Actual story execution of service 141 remains separate from these contracts.
