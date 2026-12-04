# Portable Combat attack command

`CombatCommandSelection` uses `ObjectMemory` logical addresses for the original
four-word actor-facet record. It keeps the acting registry identity leased and
subscribes to `re_select_command` for its own typed domain. `DispatchAttack`
runs the shared 0x541B10 producer, 0x57C440 dispatcher and 0x57CBD0 Attack
selection. The service supplies the actor's actual attack mode and first
opposing stage actor. A mode of one routes the first opponent to
`re_select_command_target`; other modes route `start_select_target`. Both
target events borrow the record synchronously. Subscribers must copy any data
needed after return and may use `OwnsCurrentPayload` and `ReadWord` only while
the typed callback is active. Actor and automatic target remain leased through
their dispatch. No host pointers enter the 32-bit record.

The router admits one owner per domain and restores provenance across nested
dispatches. Its original one-argument claim remains the unique default domain,
so existing Combat stat event ownership retains its original constraint.
Other commands, target confirmation and execution require their own production
bindings; this module alone does not establish a playable battle.
