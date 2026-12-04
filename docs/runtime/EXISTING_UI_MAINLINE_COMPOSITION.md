# Reusing existing UI owners in the librw mainline diagnostic

The optional `--existing-ui` mode composes existing ChapterUiSession,
ChapterSceneHudUi, ChapterStatusUi and ChapterDamageUi objects. It does not
implement or alter their UI behavior, replace their callbacks, or supply dummy
HUD/status/damage bindings. These dependencies remain in a private diagnostic
module; the game-facing ChapterHost/render interfaces import no UI implementation
or native graphics API. Owners retire before StopGame and backend destruction.

This mode updates the existing logical UI owners but does not render UI pages.
Dialogue still uses the diagnostic's single-page logical configuration and
normal confirmations. Tutorial closes use the normal generation/id close API.
It is not a UI layout, appearance or interaction acceptance test.

The default UI-free mode remains available to reproduce the earlier missing-HUD
boundary. The diagnostic now also records player-navigation.json and
controller.json. After the original NewGame script finishes in Q01 with the
controller enabled, it verifies64 additional idle frames before stopping.
It supplies no movement inputs and does not bypass collision, event or script
services. A diagnostic exit0 means a report was saved; check boundary.json for
its actual endpoint.

## Evidence (2026-11-10)

Directory:
`H:/PAL4/artifacts/librw-original-targets-20261107/existing-ui-composition-20261110`.

- `sdl-message` and `sdl-software` both reach Q01_unlocked_idle_64_frames at
  step4466, with50 confirmations,4441 scene draws and two skipped movie tokens.
  Original NewGame bytecode finishes without a script error. Player0 is active
  at(-579,56,-421), rotation(0,174,0); the controller is enabled and motion is idle.
- All25 dialogue records, complete endpoint reports, player-navigation snapshots
  and controller snapshots match exactly between those runs. The25 dialogue
  inputs also match the preceding UI-free run through its HUD boundary.
  This is logical replay evidence, not complete actor/RNG/whole-frame equality
  or an original-PC paired run.
- The runs requested GALLIUM_DRIVER=d3d12 and GALLIUM_DRIVER=llvmpipe respectively.
  The diagnostic did not export the actual GL renderer string, so requested
  provider configuration is the scope of that metadata. The software run does
  not replace any original or same-provider pixel baseline.
- Early exits in `sdl-initial` and `sdl-confirm` produced no endpoint report.
  WSL subsequently showed a new kernel boot and unclean journal shutdown.
  The relationship and root cause remain unresolved; neither exit is waived
  or reclassified as a passing run. CEGUI exception translation and setup-error
  persistence were added to the private adapter to preserve future failures.
- The Android native diagnostic links successfully; both changed diagnostic
  sources pass ARM64 syntax checks. Its dynamic dependencies are only EGL,
  GLESv3, dl, m, libc++_shared and libc. Android execution of this new mode is
  unverified: the emulator process had exited and ADB listed no devices.
  The earlier Android UI-free mainline and image evidence remains separate.
- No game APK/ELF/NRO package was generated, no application was installed, and
  no original reference process input or writes were performed.

Explicit targets are `pal4_chapter_mainline_probe` in the GL3 probe build and
`pal4_android_chapter_mainline_probe` in the Android native diagnostic build.
Use a fresh output directory:

```text
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy pal4_chapter_mainline_probe GAMEDATA NEW_OUTPUT --existing-ui
```

Free walking, event navigation, cave/battle progression, full first-chapter
acceptance, original-PC side-by-side whole-frame acceptance, Switch hardware
validation and deferred Apple validation remain outstanding. UI migration stays
with its separate implementation branch.

The later optional [direction-input diagnostic](MAINLINE_DIRECTION_INPUT.md)
extends the idle checkpoint through a short actual Q01→N01 movement/EVF route.
Its same-provider replay passes; original-PC movement equivalence and complete
first-chapter progression remain unverified.
