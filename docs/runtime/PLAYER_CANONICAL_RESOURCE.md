# Actual player resource owner

The default chapter PlayerActions factory now creates a canonical resource
owner before its first native animation selection. PlayerRoster retains one
shared92-word allocation and the actual SceneObjectResource per instantiated
player. SceneActorResourceServices retains that same allocation for pose/shadow
borrowers; clearing the logical roster cannot leave a dangling resource span.
There is no copied GameResourceManager or reconstructed private SDK object.

## Data flow and shared policy

ChapterSceneRenderer::BindPlayerResource reads the user's original CPK shadow
member and shared hook-name owner, verifies actual UVA member/material absence,
and uses the existing Construct, ActorResourcePose and ActorShadowBinding.
Order is source-Clump bounds/Finalize, shadow/light construction, actual
position/rotation, native animation selection, then active-scene camera enable.
Present but unbound UVA is rejected. All four original models have real shadow
resources in the tested original data; inactive players keep their Clump/light
without allocating a shadow camera.

PlayerRoster setters now drive actual resource position/rotation events before
publishing logical values. LeaderRuntime::CopyTransform calls those setters.
The shared441730 transition can invoke the real PlayerActions C01 selection
at its original action point; OnRemove/OnAdd disable/enable the actual shadow
camera. The equal-leader path remains a no-op. Party registration is a separate
game service, not synthesized by the resource factory.

PlayerActions updates each active player's bound resource/mask before advancing
that player's existing playback. The mask consumes the already-produced prior
HAnim pose. Render preparation no longer overwrites a bound player's root with
InstanceMatrix. Body rendering invokes shared GameResourceFrameView::RenderClump
against the actual camera and cached resource sphere; word7 tracks admission.
The main chapter visits active players in original slot order. The numeric PC
manager and live roster share VisitActivePlayerSlots (original441450); the port
does not manufacture a PlayerManagerObjectState to feed this iteration.

## Scene and device lifetime

The chapter leaves existing player cameras before loading a replacement world.
After destination resources exist, the renderer rebinds persistent owners to
that actual BSP and transfers the same renderer resources. A fixed-size rollback
list records successful handoffs without allocation; if a later player rejects,
earlier owners return to the old world before the new arena is published.
Clump/light/root, canonical words, playback identity, clocks and produced pose
are preserved. The next actual action/scene-entry event enables the camera.

Full shadow checkpoint recreation is still unimplemented. Capture, player action
retirement and chapter abandonment reject canonical player owners before
freezing gameplay. The old chapter_host_handoff test's now-invalid whole-device
recovery expectations have been replaced by actual default new-game startup,
body rendering and nonmutating rejection checks. Supported actor-only recovery
remains covered by player_native_consumers and chapter_runtime_checkpoint.

## Evidence and limits

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/player-canonical-owner-20261109`.

- Active IDB/input identity was reread. Bodies441730,441450,441490,667510 and
  667620 match the canonical PAL4.exe bytes. The identity JSON includes hashes
  and pseudocode. The canonical EXE SHA256 is
  `9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`.
- The player fixture uses actual Role/Upgrade/actor/shadow/world CPK resources,
  actual roster/actions and the production factory. All four players'12 input
  words and13 root modelling/flag words match the saved read-only original
  same-input record. This is100 checked words, not whole-actor equivalence.
- SDL/offscreen and Android/SwiftShader verify body admission, prior-pose mask
  equality,93-vertex actual projection, setters, leader copying/camera lifetime,
  same-leader no-op, persistent Q01/N01 resources/clocks, rollback after a later
  active-camera rejection, retained storage after roster clear and complete
  Frame/light cleanup after backend destruction.
- The first allocation check used a pre-world baseline before lazy ambient-light
  creation. Its failure is retained as a harness error. The corrected test
  destroys the complete backend and requires zero Frames/lights; it does not
  waive an allocation leak.
- The actual ChapterHost follows original CSB new game, completes the two movie
  tokens, reaches N01 dialogue, creates the default canonical player/shadow,
  draws its native body and checks unsupported handoff leaves gameplay intact.
  This standalone diagnostic does not build or install the game.
- Final SDL/Android runs have identical4,420 exported numeric words (100 root
  words,2,160 prior-pose words and2,160 post-transfer pose words). All14 strict
  same-provider image comparisons pass, including the later-player handoff
  rejection rollback. Cross-provider acceptance still fails: the updated32x32
  mask differs at8 RGB pixels (maximum channel delta1); the800x600 projected
  scene differs at315,090 RGB pixels. Unscaled pairs and absolute differences
  are preserved; neither tolerances nor replacement baselines are used.
- Eight changed production sources pass Switch and Android ARM64 syntax checks
  using their actual target flags. Shared PC player-manager operations, player
  initialization/equipment/movement tests, actor-only player recovery, populated
  Q03/XN03 NPC shadow regression and CPU-only public headers pass. The Android
  helper's dynamic dependencies contain EGL/GLES/dl/math/C++/C runtime libraries,
  with no original Windows DLL import. This verifies the helper, not every
  outstanding release target.

Full original player scene-entry property/material callback wiring, detailed
ActorControl entry side effects, ActorInstance child bounds at+524 (separate from the92-word resource prefix), strict fog
shading acceptance and remaining non-character frame services, active-shadow checkpoint recreation, original
whole-frame and cross-driver image acceptance remain separate work. In
particular, the historical Android/desktop raster gap is not waived by matching
CPU operands or independent masks. The current fixture controls party membership
as input; it does not claim the party registration/mainline has passed. UI is
unchanged. Apple hardware validation remains deferred by the user.

Player/NPC camera-phase placement is now connected through shared original
dispatch and actual CPK fog metadata; see [shadow frame phases](CHAPTER_SHADOW_PASSES.md).

The519816 loading-time conversion now uses the shared original scene-selection
gate and existing441730 transition with actual destination-bound player owners.
Final flag initialization preserves that camera and activates the current
leader; scene-mode and binding callbacks use the destination type explicitly.
See [player scene loading](SCENE_PLAYER_LOADING.md) for original-byte provenance,
controlled input/resource tests and the remaining full entry-callback limits.
