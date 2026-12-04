# M01 Magic Lesson Boundary

This is a source and retained-evidence audit, not a completed SDL lesson.
The original `I:/Games/original/gamepatch/gamedata/EditData/script/M01.cs`
executes dialogue 40161-40167 after the first scripted battle, shows tutorial
26, grants the Magic and System permissions, and calls `giOpenSystemUi(3)`.
After returning it loops through dialogue 40168 and reopens that page until
`giCheckMagicMastered()` succeeds. Dialogue 40169 then leads to the second
scripted 2602 battle. The two `giSetFullHP/MP` calls before that battle are
original script operations, not permission for a driver to change stats.

## Existing Owners And Gaps

* `GameServices::Invoke` routes grant calls 157 and 160 to the actual
  `SystemUiPermissions` and `GameDataEntries` in `game_session.cpp`.
  `ScriptSystemUi::GrantMagic` (original 0x5D6E10) writes permission entries
  20 and 19. These flags do not teach a spell.
* Service 158 (`giOpenSystemUi`) dispatches through the application-supplied
  `open_system_ui` callback. Linux SDL installs it in
  `ChapterSystemApplication`; an application without that owner remains
  unbound. Service 161 binds the actual PlayerRoster through
  `PartyHasMasteredMagic` and `ScriptPartyMagicQuery::AnyMastered`. The Win32
  callback routes these to `ScriptSystemUi::Open` (0x5D6D50) and
  `ScriptPartyMagicQuery::AnyMastered` (0x5D6E50), respectively.
* The original mastery query visits all four Player slots, requires the
  Player +0xB08 party-membership word, and checks whether any of the five
  indexed arrays at Player +0x938 contains a value. In portable state,
  `player_leader.cpp` maps +0xB08 to `PlayerSlot.inventory_enabled`; Scene
  `active` is a different flag. The actual arrays are
  `PlayerSlot.combat_source.Collections().indexed`. Permission entries,
  points and the separate `learned` array are not substitutes for this query.
  The portable adapter uses the existing query algorithm over those owners;
  its focused contract covers inactive membership, empty sets and all five
  categories.
* `ScriptSystemUi::Open` enters state 2 and dispatches the UI event with
  `index + 1`; for 3, `SystemToolbarClickActions::HandleClick3` chooses
  toolbar offset 68 and `SystemToolbarOperations` emits Magic event
  `0x8A81D0`. The native adapter is `NativeScriptSystemUiRuntime`.
  Linux SDL's `ChapterSystemApplication` registers state 2, captures Scene,
  selects the requested page and returns to Scene; `sdl_game/main.cpp`
  supplies its input, render and lifetime. The Switch entry point now has
  the same System owner, presenter capture and paired input edges in source;
  it has not been cross-built or device-validated. Combat bootstrap/audio
  integration on Switch remains separate and incomplete.
* Shared CEGUI `ChapterSystemUi` binds `ChapterMagicUi` for the Magic event,
  using the original database, shared frame manager, hints and sound supplied
  by `ChapterSystemApplication`. `ChapterCombatGameplayUi::MagicSelector`
  remains a separate Combat selection page. This source wiring alone does not
  demonstrate the script-driven lesson, page interaction or Scene return.
* The prior PC owner `NativeSystemMagicPage` composes
  `NativeMagicWindowLayout`, `NativeMagicWindowPresentation`,
  `NativeMagicWindowInteraction`, and `NativeMagicWindowPointAction`; it
  uses the real party, records, sound, hint, timer and SkillSystem owners.
  Those adapters depend on Win32 DLL APIs and original-layout pointers and
  are not portable drop-ins. The portable learning owner uses shared
  `MagicWindow*` algorithms, including `MagicWindowClickHandler::Handle`
  (original 0x459780), and actual `ScenePlayerCombatSource` storage. A learning
  click must preserve threshold and remaining-point checks, the indexed
  key/value and learned-array updates, Player stat update, hint and sound;
  do not add a display-only copy. Existing `ScenePlayerSkillPropertyHost`
  handles Player property state and skill contexts, but does not itself
  provide the complete learning action.

## Learning Write Ownership

The native point adapter supplies the following existing Player fields to the
shared click handler. These mappings alone do not validate the composed page:

* Skill point key/value records use `Collections().properties[category]`;
  the mastered skill IDs use `Collections().indexed[category]`. Both belong
  to the same `ScenePlayerCombatSource` used by service 161 and Combat copy.
* `NativePlayerScriptPropertyRuntime::Set(script, 0x24, category, amount)`
  calls `GameObjectPropertyAccess::AdjustIndexed`, whose getter/setter slots
  read and write property words `116 + category`. These correspond to
  `PlayerActorState.current[31 + category]`. The subsequent PlayerStatSlots
  write changes `base[31 + category]` separately.
* The available point input is current word 55 (level), plus 9 for role ID 2
  or 4 otherwise, minus the unsigned total of the five key/value categories.
  Player +0xA48 is the role ID, represented by `Role().words[5]`.
* `ScenePlayerCombatSource::UpdateProgress` rewrites both element arrays from
  `PlayerSlot.progress.base/effective.elements`, including on existing health
  and equipment paths. A learning owner must keep these representations
  coherent or a later update can erase the learned point attributes.
* The seven mine-skill save fields at Player +0xAEC..+0xB04 are independent
  of these five element words and must not be reused for this operation.

`PlayerMagicLearning` now applies the shared click, collection, property and
stat algorithms to staged copies of the actual Player state and commits the
result to that owner. It maps the resulting base/current words back to the
existing PlayerProgress elements, and rejects the unbound cast-dialog path.
The focused original-package contract restores save 0 Player records, selects
the first Water row from the real Magic table, and verifies the five-point
learning operation, service 161, insufficient points, duplicate click, health
refresh, owner capture/restore and an original equipment refresh. Its isolated
HOST run reports `skill=5000 threshold=5 before=5` and `remaining=0 water=5
mastered=1`. The post-layout-freeze run is recorded in
`H:/PAL4/artifacts/combat-mainline-20261111/player-magic-learning-original-isolated-optional-20261112.log`.
This is a data-owner contract, not a CEGUI page or SDL lesson run;
the hint, sound and cast presentation remain unbound here.

## Next Integration And Acceptance

1. Service 161 is now bound to the real four-slot membership/collection query
   through the shared `ScriptPartyMagicQuery::AnyMastered`. The current HOST
   original-save contract passed: slot 0 false, slot 3 true, permission grant
   does not change mastery, non-party entries are excluded, and all five
   categories are observed. Evidence:
   `H:/PAL4/artifacts/combat-mainline-20261111/party-magic-query-original-root-20261112.log`.
   This focused metadata/query check does not exercise the Magic learning page
   or an ordinary script-driven lesson.
2. Validate Linux's composed System state, service 158 and selector 4 through
   the real script, including Scene pause/resume, page close and failure
   lifecycle. Connect the corresponding System application owner, frame,
   input and render lifecycle in the Switch entry point before device testing.
3. Validate the composed Magic page and learning action over the same Scene
   Player collections, GameDB, permissions, hints, audio and timer owners.
4. Run from the actual first scripted battle return using ordinary input:
   acknowledge 40161-40167, close tutorial 26 and any real System help,
   select Water with `2`, select the first spell with Enter, then use Escape
   until Scene resumes. Retained original/native run447 observed 5 available
   points become 0, Water points 0 become 5 and the first spell's button
   changes; it then reached 40169. Its actual input receipts and numerical
   evidence are under `H:/PAL4/objs/runs/m01-resource447/` and
   `game/ports/windows_rw/renderware/m01_mainline_comparison_native.md`.
5. Assert the live party collection changed and service 161 now returns true;
   confirm a no-learning exit follows the real 40168/reopen path. Continue
   to the real second request. Capture original and SDL frames with absolute
   RGB difference images when making visual comparisons.

Historical paired results used controlled CRT random state and bounded UI
sampling. No current SDL route, unmodified natural-RNG full battle, or Switch
acceptance is established by this audit.
