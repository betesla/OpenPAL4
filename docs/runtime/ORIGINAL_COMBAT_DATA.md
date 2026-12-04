# Original Combat data

The original database parser retains the complete `Monster` and `Skill`
schemas and rows in `combat_tables`, separately from player tables. Text is
decoded to UTF-8 as with the existing player tables. `ReadOriginalCombatData`
owns typed integer, float and string fields keyed by original names and indexes
records by `MONSTER_ID` and Skill `ID`; no 32-bit host pointers are stored.
The Monster base defaults use shared `GameDataStructureState` and
`GameDataRaceStats`, with offsets from `NativePlayerBasicFieldSchema`, before
the original row overwrites them. Extra row fields remain visible; this does
not establish that every extension field has been mapped into a live actor.

This provides data ownership only. Combat actor models, skills, event routing,
rosters, entry effects and live stats mutation remain unimplemented on Android.
The original-data test prints raw table sizes and the M01 MST encounter IDs
before interpreting records, then checks each ID and Skill 17020.

Linux and Android original-CPK runs now pass: Monster has 91 fields / 127 rows,
Skill has 21 fields / 700 rows, and M01/1 actually references 2500 and 2501.
Every raw field in those rows is checked against the typed record. Original
2500 uses model 402 and maximum HP 70; 2501 uses model 401 and maximum HP 30.
These are source-record values, not live battle-health initialization. Evidence:
`H:/PAL4/artifacts/android-mainline-wave2/combat-data-host.log` and
`android-combat-data-results.json`.
