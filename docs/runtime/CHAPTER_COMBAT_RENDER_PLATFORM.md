# Chapter Combat render platform

`ChapterCombatRenderPlatform` assembles the existing portable scene renderer,
device frame owner, system update owner and scene frame runtime. It borrows the
render backend, camera, shared `CombatSystemFrameState`, effect playback,
frame-word source, arena processor and update host. Render state comes from
the same `state.phase` used by update; timed effects call `EffectPlayback::Advance`.
The required hooks must dispatch to live owners, including the UI, console,
game objects, script events and quick-end candidate operations.

Construct the platform first. Use `SceneRenderer()` as both the world model
services and world scene render owner for `CombatStartOwner`; use its
`CreateActorRenderConsumers` as the actor render binding factory. Construct
Start and call `BindStart` before entering Combat. Supply `SceneFrame()`,
`FrameRenderer()` and `SceneUpdate()` to the application composition. The
`CombatStateLifecycleBridge::Render` binds the frame token through the optional
`ICombatSceneFrameBinding` capability and clears it on both success and failure.
The update host should be the existing
`ChapterCombatUpdateHost`, with the application Scene result consumer bound.

On leave, the runtime invokes the Start session retirement while its world
lease remains alive. Actor and GPU world resources must retire before the
lease is released. Only then call `UnbindStart`; destroy Start before the
platform, and keep the backend and other borrowed owners alive throughout.

This assembly does not itself provide the live arena frame processor,
frame-word source, UI, system update, or result recipient. It is not evidence
of normal encounter entry, battle completion, or Switch performance.

The original 58AF70 dereferences the frame word in its inactive/phase-zero
fallback; the native 519C50 adapter identifies that value as the camera passed
to the complete arena world-frame processor. The application's incrementing
render token is an identity, not that camera. Its current render request holds
dimensions, view projection and readback, but no equivalent live camera or
complete arena processor; these must come from the actual scene frame context.

`ChapterWorldFrameContext` supplies the two portable frame interfaces when a
complete `IChapterWorldFrameRuntime` exists. The application must begin it
with its current render token, the real camera's logical identity and its
borrowed `GameCameraSystem`, and end it after dispatch. Its runtime validates
that identity and the arena, requires an active device frame, and receives the full
`ProcessFrame` call. The identity must be resolved by that real runtime; it is
not derived from the render token or camera pose. The context rejects foreign
and nested dispatch and recovers its processing guard after exceptions.

`ChapterWorldFrameRuntime` now binds the shared 519C50 dispatcher to the actual
chapter fog state and world renderer. Its world-ready gate reads the owning
`WorldUvAnimations` +48 word. It runs the actual render-state apply, world draw,
scene pass and render-state clear operations. The shared chapter phase owner also
binds actual player, NPC and monster render and camera-shadow operations; scene
effects use the live EffectPlayback and renderer. Unimplemented manager phases
fail explicitly. On failure it attempts the scene queue drain and render-state clear.
The renderer enforces the active-device-frame precondition when those operations
run; camera identity validation alone does not establish that precondition.

No complete production implementation of the runtime is supplied yet. In
particular, the current chapter renderer begins and ends its own device frame,
while the Combat lifecycle invokes arena fallback before `CombatRenderFrameOwner`
begins one. Integration must reconcile that ordering and implement every 519C50
operation against live scene owners; character and shadow phase adapters alone
do not meet the required runtime contract.

The ordinary chapter renderer uses the same GOB, character and shadow consumers.
The runtime requires the actual call-local view-projection matrix and pre-frame
actor preparation. The real ArenaSkill owner is visited: an empty first array
passes, while any record reports the missing actor renderer. The first M01
original-resource probe reached the previously missing Pet manager after four
GOB and one monster draw. `ChapterPetOwner` now constructs the shared original
PetManager and base members, and supplies the same +654 state to controller
reset and the shared ConditionalUpdate render gate. Active pet asset loading and
rendering remain unavailable; a save requesting an enabled pet is rejected.
The original M01/1 offscreen probe now completes the shared 519C50 frame with
four GOB and one monster draw, using session Pet and PalObject owners and live
player feedback queues. Evidence: `H:/PAL4/artifacts/m01-worldframe-complete-20261111/`.
This bounded frame is not normal encounter or battle acceptance; indirect
PalObject registration sources remain unverified.
Q01 image and submission equivalence after GOB extraction is also unverified.

The final player-related phase dispatches the actual ChapterDamageUi +AA8
queues for active PlayerRoster slots with the world-frame camera identity.
The former unconditional SDL and Android UI-pass draw was removed. The original
CPK UI regression with synthetic actor geometry passed: damage was visible for
the active player, hidden while inactive without deleting the queue entry,
and visible again after reactivation. Evidence:
`H:/PAL4/artifacts/chapter-damage-frame-fixed2-20261111/`.

The world-frame runtime dispatches `ChapterHost::scene_renderer->DrawScenePass()`
for the actual sky, water, sequence and geometry queues. The renderer requires
an active frame and completed world pass.
The original `GameWorldRenderer` +48 readiness field is exposed by the world
UV resource owner and must not be replaced by a constant successful world draw.
