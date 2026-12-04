# Chapter application global state

`ChapterApplicationGlobalState` owns one `GameRenderState`, the associated
`GameConfigWords`, and one `DialogManagerState`. It calls the shared
`GameConfigInitializer`, `DialogManagerLifecycle::Construct`, and
`DialogManagerSettings::Load` in order, then registers those same objects with
the application binding. On close it unregisters them before the original
DialogManager cleanup. The application owns the render-system timer shutdown.

The supplied runtimes must implement actual config loading, settings storage,
tree allocation and cleanup, audio levels, effect scale and state registration.
`Bind` must roll back its own registrations on failure. The constructor requires
the original constructor scratch input and game identity from its caller. It
does not create dummy trees or derive Combat choice settings from the unrelated
portable `pal4-port.set` format.

The Linux SDL entry point creates this owner from the parent of `--data` and
borrows its objects into `ChapterHost`. Render/debug consumers and the ordinary
Combat composition still need to consume these same objects.

`ChapterGameConfigRuntime` now supplies the SDL configuration portion. It
reads the original binary `config.cfg` using `BinaryXmlConfig`, writes to the
application's log, and owns an SDL timer subsystem reference. SDL exposes no
WinMM timer-period capabilities, so it preserves the initial capability words
and uses SDL's timer subsystem instead of claiming a Windows timer period.
An isolated O2 contract has run against the original game's config file and
checked all five parsed fields and the initialized flags. Applying the config
to the actual window and registering render/debug consumers remain application
integration work.

`NativeDialogSettingsSnapshot` can bind the state passed to the settings
reader during reset. Its reader and writer share the same ordered discovery
trees, and `ChapterRewardDiscovery` binds item and equipment acquisition to
trees 148 and 164. The snapshot, reader, writer, inventory binding and global
state must have coordinated lifetimes. A 64-bit file round-trip contract passes
with controlled item and equipment definitions and actual inventory acquisition;
Live audio/effect services and application wiring remain necessary before this
is a production global-settings integration.

`ChapterSdlGlobalState` provides a process-owned config runtime, snapshot,
reader, writer and `ChapterSettingsTreeRuntime`. The tree lifecycle and file
reader/writer share the same `DialogManagerState` and snapshot storage. An
isolated integration test copied the original `config.cfg` and `pal4.set` from
both `/mnt/i/Games/original` and `/mnt/i/Games/PAL4_game`, compared the loaded
scalar words and four trees, and verified a monster-progress save and reload in
a temporary directory. It also checked missing-file defaults and closed-state
rejection. Original files were not modified.

In the Linux SDL host, Machine event progress and item/equipment discovery use
the borrowed snapshot's trees; standalone portable hosts retain their local
Machine event vector. Each game session initializes `DistanceOptimization` from
the loaded scale option. The SDL mixer applies loaded music (level 0) and sound
(level 1) volume when it opens. Live volume/scale changes and effect range are
not yet connected. The `giOpenMovieFlag` script service updates the same
global flag and invokes `host.save_global_settings`, matching the original
script callback's save operation. Loading a game merges its movie flags into
that global value. Other original save triggers, including the load-window
selection and game-slot writer, still need their ordinary application flows.
Callers must retire borrowed references before `Close()`.

The SDL entry point also binds `ChapterStorySynchronizer` to the live script
globals during a game session. Original `GameSystemData::InitializeCoreStorage`
maps Story 0 to global 0 and Story 1..37 to globals 11..47; these live values,
not the last GameData save capture, feed `DialogManagerData::MergeStoryMax`
before writing. With no session the provider returns an empty Story collection.

The isolated original-file contract now saves and reopens twice, checks all
four trees and repeated/distinct monster progress keys, and passes against both
original installation directories. It simulates progress updates, not actual
Combat sessions. The application connections have passed syntax checks but
have not yet been validated in an ordinary session or across Combat Ending.
# SDL platform binding regression (2026-11-12)

The Switch 0.3.19 entry omitted the global owners already installed by the HOST
entry. The first encounter therefore failed the real Combat factory precondition.
`ChapterSdlGlobalState::BindHost` now publishes the same live Game/Config/Settings
and settings snapshot to both entry points. It binds the settings save callback
and removes all these borrows on Close; the ChapterHost outlives this owner.
The shared `sdl_game/global_state.cmake` prevents the target from being omitted
in the Switch build graph. No alternate settings implementation is introduced.

The original-data HOST contract covers original settings/config values, save and
reload, duplicate binding rejection, and cleared pointers/callback on Close.
Switch target-compiler syntax validation covers main and both global-state
sources; these checks do not establish a repaired hardware encounter.
