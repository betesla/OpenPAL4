# Combat Player writeback

`SyncCombatPlayers` writes the live Combat roster's Player data and invokes
the shared `ActorManagerPlayerCollection::SyncPlayers` and
`ActorManagerPlayerDataTransfer::CopyToPlayer` algorithms. The latter copies
actor records, role data, equipment and collections, cleans skill lists,
refreshes equipment and properties twice, revives zero HP to one, and restores
the destination priority. Equipment modifiers use the live inventory instance
snapshots. Unknown actor turn values remain unknown until an actual writer
sets them.

The shared cleanup removes copied timed and permanent Scene skill contexts;
the original Player slot 304 removal callback is a reviewed empty function.
With the live SkillSystem and original database, writeback collects permanent
equipment, Magic and Stunt skills, then applies the shared HandleFade and refresh
algorithms against the Scene Player. Only the recovered scalar callback family
is currently bound; other callbacks and nonzero Scene element bonuses remain
unsupported. Writes
already performed remain visible when a later unsupported operation fails;
the unsupported-operation exception itself is a portable limitation.
`ChapterCombatUi` exposes a
borrowed `BindPlayerWriteback` binding and implements the original UI
`SyncPlayers` callback. Binding verifies that Start and equipment share the
given Player roster; the application must keep Start, Player roster, equipment
and SkillSystem owners alive through End. Application End lifecycle binding is
still pending.

IDA `0x5388d0` writes each destination field directly. In particular, if the
final sound-string `Grow` at `0x538b0a` returns false, the native routine skips
that string and continues into cleanup and refresh; it does not roll back the
earlier fields. Portable string allocation exceptions are not equivalent to
that native allocation-failure path.

`combat_player_writeback_original_fixture.cpp` exercises the adapter against a
live original-data M01 Combat roster. The explicitly selected UI-stage slice
passed in `H:/PAL4/artifacts/combat-mainline-20261111/ui-writeback-latest-root.log`.
It checks direct writeback, copied timed and permanent cleanup, destination
priority, zero HP recovery and changed Role/collection fields. A separate
original Stunt passive slice passed, including its live Scene skill context and
property refresh (`ui-passive-writeback-root.log` in the same directory). Other
callback families and the complete application End flow remain unverified.
