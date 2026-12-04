# PlayerManager save boundary

`ReadPlayerManagerSaveSection` and `WritePlayerManagerSaveSection` consume or
append one complete `P_MGR_SERIALIZE_FLAG` section at the caller's current
archive cursor. The wire order is four `PR_SERIALIZE_FLAG` groups (BASIC XML,
Player XML, then HostServer) followed by the 1.1 `P_MGR` document. The manager
XML is followed directly by the raw ArenaCache count, without another marker.

`PlayerManagerSaveState` owns all staged role values: the schema-typed BASIC
and Player attributes, ordered forbidden-skill IDs, and all eleven HostServer
arrays per role. The HostServer adapter reuses `HostServerDataCodec` through
bounded value-owned memory handles; it does not expose a native player image or
retain archive pointers. The staged metadata owns `Leading`, leader position
and rotation, `Valid0..3`, and `CameraAutoSeek`.

The generic BASIC and Player document writers live in
`PlayerBasicSaveDocumentSerializer` and `PlayerSaveDocumentSerializer`. The
native 32-bit pointer adapters delegate to these same writers, while the
portable path supplies typed values. This keeps the 84-field and 114-field
schemas and `ForbidenSkill` decimal encoding shared across both paths.

`CapturePlayerManagerSaveSection` maps BASIC and Player fields from
`PlayerRoster`, `ScenePlayerCombatSource`, and `EquipmentInventory`. The
seven `EMS_*` values at Player schema offsets 2796 through 2820 are now owned
by `PlayerSlot::mine_skill_words`, matching the original PlayerManager slot
tail. The values are optional until an original save or explicit property
write supplies them. The original PlayerManager slot constructor does not
initialize these offsets, so capture rejects an unset value instead of
substituting zero. Full Player owner restoration loads all seven signed XML integers by
schema offset, preserving their exact 32-bit patterns; save capture reads the
same owner. `PlayerRoster::MineSkillProperty` and `SetMineSkillProperty` address
these values using the original slot offsets. These accessors do not claim the
original EMS script/event mutation chain is ported.

HostServer arrays, forbidden-skill lists and Valid words remain explicit
`PlayerManagerSaveBindings` inputs. Their real owners must be mapped by the
calling host adapter; absent bindings are errors, while an explicitly bound
empty vector is a valid empty collection. The output is staged before append,
so a missing field or invalid later role leaves the destination archive
unchanged.

The portable reader stages all four role documents, arrays and manager
metadata, then continues through `NativeArenaCacheSaveSection::ParsePrefix`,
the `ARENA` marker/document, `CAM_MGR`, and the final `Actor-Controller`
document. The final reader requires exact EOF. Cache-prefix failure uses the
archive reader's cursor rollback; it does not scan for later markers.

ARENA scene loading, camera-mode application, and actor-control initialization
have shared gameplay readers that require live scene, camera, input, movement,
and audio services. The portable payload owner preserves and validates their
typed XML documents but does not call those services or apply the documents to
gameplay owners. The current application path is already composed in
`NativeGameSaveLoad` through `NativeArenaConfigLoadRuntime::Deserialize`
(`GameArenaConfigDeserializer`), `NativeCameraManagerOwner::LoadConfig`
(`CameraConfigLoader`), and the host's
`NativeActorControlConfigLoadRuntime::Deserialize`
(`PalActorControlConfigInitializer`). Those adapters keep required live scene,
camera, input, movement, and audio services explicit. Actor resources are not
part of save state.

`RestorePlayerManagerProgress` applies the schema-backed 84-word BASIC and
Player records to each role's `ScenePlayerCombatSource`, then mirrors the
represented base/effective stats and level, experience, HP, MP and rage into
`PlayerProgress`. It validates enum indices, requires both schemas to cover all
84 words, and stages all four roles before committing. The combat records are
assigned verbatim, so saved opaque words and health-status word 77 are retained
instead of recomputed. The native path loads BASIC with
`NativePlayerBasicLoadRuntime` (`EventPropertyBinding`/`PropertyAccess`) and
Player scalars with `NativePlayerScriptPropertyRuntime`; this portable slice
reuses the same schemas and preserves their final saved word state, but does not
invoke per-field script callbacks or their external effects. Equipment text,
skill collections, HostServer arrays and database role strings still require
their actual role, inventory and collection owners.

`RestorePlayerManagerNavigation` applies `Leading`, the leader transform and
`CameraAutoSeek` to an already prepared, graphics-live `PlayerRoster`. Call it
after roster and scene resources exist. It checks the leader index and finite
transforms before changing roster state. These functions do not restore
ArenaCache, ARENA, camera-manager or actor-controller owners; those remain
separate live restore work.

`player_manager_save_tests` covers generated roundtrips, all four role schemas,
HostServer word/pair/trailing arrays, forbidden-skill order and duplicates,
validity values, negative ArenaCache tags, minimap headers and words, the exact
post-Inventory EOF, cache-prefix cursor rollback, and failure-before-append.
Original archive mode reads GameData and Inventory first, then decodes and
byte-compares the complete PlayerManager-through-Actor-Controller suffix for
every supplied save slot. It also applies the supported PlayerProgress and
navigation fields from each canonical suffix to a prepared roster. The test
does not claim ChapterHost or UI save/load integration.
