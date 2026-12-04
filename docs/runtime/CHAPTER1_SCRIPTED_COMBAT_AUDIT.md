# First chapter scripted combat audit

The existing original/native comparison reached the first scripted KuiZhao
battle with Player 1001/1002 and Monster 2579/2580/2580. Its recorded config
is `4,2579,1,0,2` and flags `1,1,1`; the original 57C370 callback returns
result 2 when Monster 2579 reaches turn 4. Fourteen actual defenses reached
the Scene return without writing HP or outcome. See
`H:/PAL4/objs/runs/m01-resource447/m01-first-combat-config.json`,
`m01-first-battle-verdict.json` and
`game/ports/windows_rw/renderware/m01_mainline_comparison_native.md`.

The second scripted battle uses 2602/2580/2580 and ends on Monster 2602's
turn 7 with result 2. Existing paired observations include actual Player Ice
Magic triggering Skill 7500 and later the boss's multi-target Skill 7701; see
`game/ports/windows_rw/input/comparison_second_boss_native.md`. A separate gamepatch
reference `H:/PAL4/objs/resource-io-benchmark/gamepatch/gamedata/EditData/script/M01.cs`
contains both configurations in `func2004`, but is not proof of the current
original CPK script by itself.

`combat_chapter1_ai_probe.cpp` was linked separately from existing HOST
archives and run against `I:/Games/original/gamedata/database.cpk`, exit 0:

- 2579: AI_TYPE 21, all five `MONSTER_MAGIC` slots zero.
- 2580: AI_TYPE 17, slot 1 Magic 5702, target 2, X01, MP 30, attached Skill
  7702, target effect `H_XS019` at `hook_ef_pos`.
- 2602: AI_TYPE 17, slot 1 Magic 5701, target 4, X01, MP 30, attached Skill
  7701, target effect `H_XS021` at `hook_area`.
- Player Ice Magic 5000: target 2, MP 15, attached Skill 7500, target effect
  `H_XS001` at `hook_ef_pos`.
- The 32 AI_TYPE 17 property rows each report special attack weight 0.5,
  cure 0.2, other 0.2 and normal attack 0.1. These are data weights, not a
  claim that a particular battle must select a specific action.

The live AI producer now routes selected Magic into its Magic domain, and the
Player command and target adapters support Ice Magic. A controlled original
asset run of Player Magic 5000 reached Skill 7500, MP 30 to 15 and target HP
30 to 16, then retired the actual combat owners and restored input; see
`H:/PAL4/artifacts/combat-mainline-20261111/magic5000-slot340-root-20261112.log`.
This is not a natural AI selection or a completed scripted battle.

The two `tests/fixtures/chapter1_*_magic_roster.xml` files are controlled
test inputs using the observed original rosters and positions corroborated by
the gamepatch script excerpt. They are not captured original request XML, and
their StartType is a fixture setting. To exercise each original monster's
actual first Magic slot in the HOST contract, use the same environment and seed
as the existing M01 Magic run, plus `PAL4_TEST_ORIGINAL_MAGIC_ID=5702` with
`chapter1_first_magic_roster.xml` or `PAL4_TEST_ORIGINAL_MAGIC_ID=5701` with
`chapter1_second_magic_roster.xml`. The contract verifies the source record,
target mode, cost, attached Skill and effect binding before a controlled cast;
it does not force RNG or HP. The 5701 run passed with Skill 7701, MP 66 to
36 and target HP 210 to 171 in 331 frames, followed by owner and input cleanup;
see `H:/PAL4/artifacts/combat-mainline-20261111/magic5701-cylinder-root-20261112.log`.
The 5702 run also passed with Skill 7702, MP 66 to 36 and target HP 210 to
158 in 438 frames, followed by the same cleanup; see
`H:/PAL4/artifacts/combat-mainline-20261111/magic5702-shadow-root-20261112.log`.
Neither controlled cast proves natural AI selection or a complete battle.

```sh
EGL_PLATFORM=surfaceless SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null PAL4_TEST_ORIGINAL_MAGIC=1 PAL4_TEST_ORIGINAL_MAGIC_ID=5702 \
  /home/dministrator/pal4-builds/pal4-host-egl-20261112/pal4_combat_end_host_contract /mnt/i/Games/original/gamedata /mnt/h/PAL4/pal4_rewrite_android/src/runtime/tests/fixtures/chapter1_first_magic_roster.xml 141731117
EGL_PLATFORM=surfaceless SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 ALSOFT_DRIVERS=null PAL4_TEST_ORIGINAL_MAGIC=1 PAL4_TEST_ORIGINAL_MAGIC_ID=5701 \
  /home/dministrator/pal4-builds/pal4-host-egl-20261112/pal4_combat_end_host_contract /mnt/i/Games/original/gamedata /mnt/h/PAL4/pal4_rewrite_android/src/runtime/tests/fixtures/chapter1_second_magic_roster.xml 141731117
```

Reproduce the read-only original database probe from the existing host build:

```sh
cd /home/dministrator/pal4-builds/pal4-host-egl-20261112
g++ -std=c++20 -O2 -I/mnt/h/PAL4/pal4_rewrite_android/src/include -I/mnt/h/PAL4/pal4_rewrite_android/src/runtime/include /mnt/h/PAL4/pal4_rewrite_android/src/runtime/tests/combat/combat_chapter1_ai_probe.cpp -Wl,--start-group portable/libpal4_portable_combat_records.a portable/libpal4_portable_original_database.a portable/libpal4_portable_package.a portable/libpal4_portable_profile.a portable/libpal4_package_lzo.a portable/libpal4_game_data_stats.a portable/libpal4_binary_xml.a portable/libpal4_archive_stream.a portable/libpal4_portable_csb.a -Wl,--end-group -o /tmp/pal4_chapter1_ai_probe
/tmp/pal4_chapter1_ai_probe /mnt/i/Games/original/gamedata
```

This probe reads records and does not execute combat or modify the original
scripts. The original CPK's CSB function-to-call reconstruction and a
natural portable run of both battles remain separate verification work.

## Original save audit, 2026-11-12

The 75 current files under `I:/Games/PAL4_game/save` were decoded read-only
with `game_save_snapshot_tests.cpp` and the existing HOST libraries. The
per-slot world, area, leader and cache counts are in
`H:/PAL4/artifacts/combat-mainline-20261111/save-catalog-20261112.txt`;
the corresponding file sizes and SHA-256 hashes are in
`H:/PAL4/artifacts/combat-mainline-20261111/save-sha256-20261112.json`.
These describe the files as inspected on that date, not an immutable save set.

- Slot 0 is the early `Q01/Q01` save, SHA-256
  `6F68B45E41A292E72108FC475776CC0EBC7DE7C5DCD423CA1EF44F3966DD9800`.
  Its in-team model 101 is level 1, HP 210/210, MP 30/55, with no learned
  Magic in the five indexed collections. Model 103 is not in the team.
- Slot 1 is the only current early `M01/1` save, SHA-256
  `F98ACB6FB9B8018858EBD395C074C7AF6F17E179F55077C7890F5CA7947987E4`.
  Its hash matches the historical `global11100` inventory, after both forced
  battles. Model 101 is in the team at level 3, HP 167/306 and MP 46/61;
  its first indexed Magic collection contains 5006. Model 103 is not in the
  team and has no learned Magic. This is not a pre-battle party snapshot.
- Slot 33 is `M01/3` at a much later story state. Slot 38 is currently
  `M12/1`, SHA-256
  `1BB1DDCB7ED72DB4F8FEE9DC0BE140D9800E5E13AB1CE36D50A2F08A74BA5573`;
  its historical inventory entry refers to different bytes and cannot identify
  the present save's story prefix.

Historical paired observations identify a `global10600` checkpoint before
the memory and both encounters, but the recorded
`H:/PAL4/objs/checkpoints/cave-before-memory-global10600-20261024/` directory
was absent during this audit. The current slot 0 requires real story, party
and tutorial progression before either encounter. Do not alter slot 1's
party or learned skills, or treat the controlled roster XML as a captured
request, to manufacture a pre-battle state.

For an authentic full-battle verification, advance slot 0 through the actual
script prefix and capture the original pre-battle state and actual request
for each encounter, including the real party, learned skills and script
configuration. Preserve the observed RNG initialization/state and its
provenance; a test's explicit seed is a controlled input, and persistence of
the original RNG state in saves has not been established. Then exercise the
real player choices and natural monster AI through script result, scene return
and reward writeback. The current production battle fixture requires two
monsters and automatically dispatches player attacks, and does not establish
the scripted turn/result conditions or reward semantics for these three-monster
encounters. It is therefore not evidence of either complete scripted battle.
