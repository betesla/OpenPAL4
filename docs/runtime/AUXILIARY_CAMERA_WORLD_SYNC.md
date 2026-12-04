# World associations before auxiliary cameras

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/mainline-probe-20261110`.

The isolated production ChapterHost driver advances original CSB new game with
fixed0.017-second steps, confirms dialogue every15 steps through DialogServices,
closes tutorials through their normal close API and skips media presentation
through normal completion tokens. It executes actual frame preparation and
scene rendering on every loaded frame. It does not open an audio device,
control the original reference process, write coordinates or change story
variables. Single-page logical dialogue configuration excludes UI layout QA.
The driver is a diagnostic, not a first-chapter acceptance test; read its
boundary.json even when its process exits0. It stops at a discovered boundary
or a6000-step budget. It does not supply navigation inputs.

The initial SDL run reached Q01 after2598 steps,40 confirmations and2572 scene
draws, then rejected world synchronization because an associated actor's dirty
Frame had already been consumed. The script stack itself had no error. The
full stack and normal input log remain in sdl-initial; the exception guard has
not been weakened. This is stronger coverage than the prior first-dialogue
smoke, which never exercised the N01→Q01 load transition.

Librw Camera's default beginUpdate synchronizes the process-wide dirty Frame
list (third_party/librw/src/camera.cpp / frame.cpp). This includes auxiliary
shadow-mask cameras. The portable world's custom association owner consumes
that actual dirty-root order to publish sector ties; synchronizing only at
ChapterSceneRenderer::BeginFrame is too late if a shadow camera runs first.
ActorShadowBinding now calls its actual WorldRenderer::Synchronize immediately
before mask rendering. It reuses the existing ordered synchronization and
original shadow/animation sequence. No actor-slot sorting, frame-list rebuilding,
manual dirty-flag reset, missing-actor fallback or replacement world is added.

Runtime follow-up results are recorded separately in final-audit.json.
This fix does not complete original whole-frame parity, first-chapter story/
battle/navigation, ActorInstance child services or Switch hardware acceptance.

## Completed follow-up

Latest SDL and Android/EGL both reach step4396 after50 ordinary confirmations
and4370 actual scene draws. Both complete tutorial10 and reach the player-unlock
call at story10201 in Q01. All25 dialogue records (step,id,text), complete CSB
DebugReport strings, movie count2 and reported endpoint fields are identical
between these providers. This is exact script/input endpoint evidence; no claim
of complete actor/RNG/numeric-state or original-PC whole-frame parity is made.

The next diagnostic boundary is `scene HUD movement owner is unavailable`.
This driver deliberately has no UI owner. The existing separate
cegui041_probe/chapter_scene_hud_ui.cpp binds that service for platform UI
composition. Therefore this boundary is a missing diagnostic composition
dependency, not evidence that the product's HUD is broken. No dummy binding or
UI migration was added to get a later endpoint. Full first-chapter navigation
and battle remain unverified.

A first post-fix SDL executable retained the pre-tutorial-service driver build
and stopped at service309 instead. This stale diagnostic is retained in
sdl-sync-first; final current-source evidence is sdl-final. Android's driver
already enabled logical tutorials. The corrected SDL run matches its endpoint.
An Android resource-regression invocation initially omitted its mandatory root
fixture argument and exited at usage; the corrected command passed. Neither
invocation error is claimed as a game regression or waived as a successful run.

Both providers retain12 exact phase pairs and31 exact prior resource images.
The SDL shadow-binding enable/update/render/disable/rollback regression passes;
all16 prior image pairs are exact. Every image comparison retains unscaled
side-by-side images and absolute RGB differences. Existing cross-driver image
failures are not waived by matching script endpoints. The production shadow
translation unit passes Switch and Android ARM64 syntax checks. No game
application package was built or installed.

The later optional [existing UI composition](EXISTING_UI_MAINLINE_COMPOSITION.md)
closes the UI-free diagnostic's missing-HUD boundary on SDL by reusing actual
existing owners. NewGame finishes and retains64 unlocked idle frames in Q01.
The default driver boundary above remains reproducible; Android execution of
the optional mode and full original/first-chapter acceptance remain unverified.
