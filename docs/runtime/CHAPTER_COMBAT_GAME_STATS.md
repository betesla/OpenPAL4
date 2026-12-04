# Chapter Combat statistics owner

`ChapterCombatGameStats` owns the 620-byte statistics object published at the
canonical `ChapterCombatSystemOwner +416`. It uses the shared original-backed
`CombatGameEventHandler`, `CombatGameStats`, `CombatGameEventCallbacks`,
`CombatGameEventIterations` and the 17 `CombatScriptEventHandlers` subscriptions.
The portable layer adapts storage and event lifetimes; it does not replace the
score algorithms or use a second System image.

`ReadOriginalCombatData` reads both original `CombatPrize` records through
`GameDataEstRegistry`. Construction requires records 0 and 1. Their coefficients,
limits and rank thresholds are mapped into the same ObjectMemory as the System.
The member slot is published only after construction succeeds. Close removes
only this owner's subscriptions, clears the verified member slot and retires
the mapped images.

`score_changed` uses a distinct typed router domain and a four-byte logical
payload. The original unclamped delta is available only during its synchronous
callback, including nested dispatch. Reset retains the subscriptions and
reinitializes the statistics through the shared routine. Actor-dependent
callbacks require a bound `ICombatGameEventIterationRuntime`; missing actor
services fail explicitly.

## Verification, 2026-11-11

`pal4_chapter_combat_game_stats_contract` was built with O2 and run against
`I:/Games/original/gamedata`. It passed original two-record parsing, all 26 score
coefficients and limits, unclamped event values, payload expiry, duplicate-owner
rejection, repeated subscription cleanup, strict rank boundaries and the
canonical System +516 branch. The actor protocol fixture also verifies the
original joint-attack subscription updates stat 1, while physical attack updates
stat 21 and the target-index counter. The initial fixture incorrectly expected
joint attack to take the physical-attack path; the original subscription table
and native tests disproved that expectation. Production routing was unchanged.

Related accepted contracts cover the independently published +412 timer,
persistent +396 manager identity, and `ChapterCombatStartServices` resetting
these three actual owners in original order. Commands:

```sh
cmake --build /mnt/h/PAL4/builds/pal4-gl3-pilot-20261105 --target pal4_chapter_combat_game_stats_contract pal4_chapter_combat_timed_events_contract pal4_chapter_combat_manager_identity_contract pal4_chapter_combat_start_preparation_contract -j 6
/mnt/h/PAL4/builds/pal4-gl3-pilot-20261105/portable/pal4_chapter_combat_game_stats_contract /mnt/i/Games/original/gamedata
```

`ChapterCombatStatsActors` now supplies a borrowed live Start roster/registry
provider, ordered leased iteration and synchronous typed actor/target records.
Its original-data contract passed against the real role/monster database and
Start owners. It still requires actual secondary-motion and actor +832 services;
the test supplies explicit fixtures for those missing fields. Status-modified
property chains are rejected until their full virtual calls are bound.

These are component contracts. The normal application's complete Combat
composition is not yet bound, so this does not establish a playable battle or
correct end-of-battle rewards.
