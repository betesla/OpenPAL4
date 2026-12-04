# Player selection during scene loading

2026-11-10: the missing loading-time leader conversion is wired into the
portable chapter path. This is ordinary scene selection/resource integration,
not acceptance of every player entry/material/control callback or the chapter.

## Original evidence

Canonical original EXE SHA256:
`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`.
Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/scene-player-load-20261110`.

Active IDB/input and all3174 bytes of519310,519960,441730 and4265E0, including
out-of-line chunks, match the canonical disk EXE and read-only live original.
The original reference process is not advanced or written.

5197CC..51981B, within519310, first checks for an actual scene record. It sets
ActorControl word28 to(type!=1). Type2 skips all player membership access;
otherwise player0's B08 membership must be nonzero before calling441730 with
requested leader0. No raw index assignment substitutes for this transition.
Later519960 resets player active flags, selects the current leader's C01,
enters that player into the scene, then binds ActorControl. ResetData4413B0
only changes flags; it does not retire the just-enabled shadow camera.

## Shared implementation and actual owners

GameArenaPlayerSelection exposes this one semantic selection policy without
original addresses or graphics APIs. The existing PC GameArenaSceneRuntimeLoader
and PlayerRoster's portable adapter consume that same implementation. Existing
full PC loader event/progress/argument tests still pass; they prove this shared
policy's trace, not a full original game run.

PlayerRoster::PrepareSceneTransition requires retired old scene cameras and
destination resources already rebound to the actual new world. It publishes
the destination context consumed by the real OnAdd callback, then calls existing
PlayerManagerLeaderTransition441730 through SetLeader. C01 selection uses the
real persistent PlayerActions owner. Position/rotation copy, resource camera
remove/add, auto-seek transfer, controller binding and priority exchange use
the existing consumers in their shared original order. No copied player manager
or synthetic resource is created. Equal leader0 retains the original early return.

BindChapterPlayerActor is the common chapter bind operation for scripts and
loading. Its destination scene type is an explicit input; loading cannot read
the previous ChapterHost::arena for that value. Final initialization uses the
current leader, selects actual C01 before binding ActorControl, and preserves
the camera enabled during loading. The no-index EnterScene overload also uses
the current leader. The explicit-index overload remains for controlled fixtures.
ActorController::SetSceneMode reuses original4265E0 through PalActorControlActions.
Its shared implementation now belongs to the actor library rather than the
chapter host, so CPU actor consumers do not depend on the full game host.

## Validation scope

The player CPU suite covers real shared leader transition behavior with
controlled fixture actors: old leader1→0, action-before-transform-before-bind,
new scene membership, source transform/auto-seek/priority transfer, same-leader
no replay, player0 absent, type2 skip and current-leader default activation.
The existing full519310 loader tests preserve all15 progress events and scene
callback order. Public game headers compile without native renderer includes.

SDL/offscreen and Android/EGL resource probes use the original Role/Upgrade/
four actor/shadow/world CPKs and actual roster/actions/resource owners. Both
report M→A→B (scene mode, actual C01 selection, actual binding), correct old/new
membership and priority exchange, persistent resource/playback identity and
an enabled camera retained through final flag initialization. The party membership
arrangement is explicit controlled input; original party registration is not
claimed. Original initial100 root words remain checked against the original
same-input observation. Full original loading-time control/UI state is not
covered by those root words.

Same-provider image regressions retain unscaled pairs and absolute RGB
differences. Matching SDL/Android numeric words do not waive known cross-driver
pixel failures. The default ChapterHost smoke uses actual CSB new game and its
ordinary entry path; the resource probe covers nonzero-leader conversion.
Neither proves the complete first-chapter mainline endpoint.

Full player property/material entry callbacks, detailed ActorControl camera/HUD/
movement side effects, scene type2 gameplay, all scene-producer ordering,
active-shadow checkpoint recreation, original whole-frame parity and hardware
acceptance remain open. UI is unchanged. No game APK/NRO is generated.

## Final receipt (2026-11-10)

Latest SDL/offscreen and Android/EGL ChapterHost diagnostics both passed the
original-CSB new-game entry into the first scene dialogue, including canonical
player/body/shadow owners and nonmutating rejection of unsupported active-shadow
checkpoint abandonment. This smoke ends at the first dialogue, not the chapter end.

Resource regressions retain24 same-provider phase pairs and22 legacy image pairs
without RGB changes. Cross-provider exports match all4420 numeric words
(100 original root,2160 prior pose,2160 after scene transfer). Android strict
whole-frame raster/color equivalence remains open. Each comparison directory
contains unscaled side-by-side images and absolute RGB difference images.

All7 affected production sources pass Android ARM64 and Switch syntax checks
using their actual target flags. These are syntax receipts, not Switch execution.
The Android standalone ChapterHost helper imports only libEGL, libGLESv3, libdl,
libm, libc++_shared and libc; no original Windows DLL is a runtime dependency
of this helper. No game APK/ELF/NRO package or commit was produced.

Machine-readable receipts and source hashes: final-audit.json and
source-sha256.json under the evidence root above.

## Persistent animation restart follow-up

Evidence: `H:/PAL4/artifacts/librw-original-targets-20261107/player-entry-restart-20261110`.
Live IDA51B760 (137 bytes) matches the canonical EXE on disk. Its game-owned
entry policy calls AddClump when required, sets embedded-animation restart1,
enables the camera, processes Clump Atomics, then conditionally initializes
collision properties for a nonempty collision tree. Shared
GameArenaPlayerCallbacks already expresses this policy; Windows native address
adapters cannot be copied into64-bit portable owners. This follow-up does not
claim the entire callback is wired.

A controlled input using the actual persistent roster/playback/resource showed
that disabling restart before entry, then running the old EnterScene/C01 sequence,
left restart false. The failure observation is retained in sdl-before.
PlayerActions::SelectSceneAction now selects through the existing ActorPlayback,
sets restart through shared GameObjectEmbeddedAnimation, then enters the actual
resource scene. The chapter uses this operation before ActorControl binding.
Lazy playback construction no longer enters the scene itself; task/script action
selection retains its explicit resource entry. No second animation runtime or
renderer-dependent game interface was introduced. WriteReport now exports the
real restart flag for diagnosis.

SDL/offscreen and Android/EGL actual-resource probes verify false→true on
persistent playback. Both actual-CSB ChapterHost startup diagnostics pass again;
the complete CPU player suite also passes. All3 changed production translation
units pass Android ARM64 and Switch syntax checks. No game package was built.

Each provider retains12 exact phase pairs and31 exact prior-capture image pairs
with side-by-side and absolute RGB differences. The historical fog comparator
returns failure because it requires exactly11 legacy files; the current prior
capture has31. That failure output is retained; regression-receipt.json validates
all31 actual comparisons without tolerances or replacing baselines.

Still pending: complete scene callback/resource admission and Atomic processing,
full collision/material entry services, detailed controller effects, first-chapter
mainline completion and original whole-frame/cross-driver acceptance. The restart
fix is a verified suboperation, not full51B760 equivalence.
