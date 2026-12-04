# Chapter save application

`ReadGameSaveSnapshot` validates and stages every original archive section before
this adapter mutates a `ChapterHost`. `ApplyChapterSaveGameData`, `ApplyChapterSaveInventory`, and
`ApplyChapterSavePlayers` apply the
existing GameData, Inventory, EquipmentStock and PlayerManager restore owners in
their established order. The host must already own a cold script stack, prepared
players, their `PlayerEquipment`, tutorial state and loaded database catalogs.

The final stage returns the decoded PlayerManager metadata without binding it.
The scene loader still owns world/cache restoration, camera state, the saved
leader position/rotation handoff and PlayerManager Valid words; callers must keep
the original `GameSaveSnapshot` alive until those owners consume the ARENA,
CAM_MGR and Actor-Controller sections. The saved pet-display value is bound
to the dedicated `ChapterHost::pet_show` value; callers must not use
`ChapterHost::pet_stored_source`, which is a pet initialization/source token.
The portrait value remains in the decoded GameData section; this helper does
not map it to a guessed window timer.

`LoadChapterSave` composes these stages through the shared original
`GameSaveReader`, preserving each interleaved RNG transition. If an owner
throws while applying state, retire the cold session before continuing gameplay;
do not resume the partially restored session.
