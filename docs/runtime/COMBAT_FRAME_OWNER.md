# Combat outer frame owner

`CombatRenderFrameOwner` adapts the active portable Combat scene to the
existing `ICombatSystemFrameRenderer` boundary. Each call requires a nonzero
frame token and a current borrowed world/delta owner. It activates the named
CombatCamera, updates that camera against the current leased world, asks
`CombatSceneRender` to submit the resulting camera while the device is idle,
then runs `RenderDevice::beginFrame`, the supplied
`ICombatSystemFrameRenderer`, optional readback, and `RenderDevice::endFrame`.
The production camera-preparation callback is
`CombatSceneRender::PrepareFrameCamera`.

Readback runs synchronously after rendering and before EndFrame. A throwing
renderer or readback callback makes one cleanup EndFrame attempt; the original
exception is rethrown when cleanup succeeds. If EndFrame cleanup also fails,
that failure is reported explicitly. Failed BeginFrame never gets a second
EndFrame attempt.

This owner does not call Present. The platform/window owner retains presentation
responsibility and may present after this method returns. It also does not
provide missing CombatSystemRender delegates such as game-object/effect, UI,
Console, Debug, or inactive-state ownership. It does not claim full Combat
frame readiness.

The SDL `PhaseFrame` adapter consumes the completed active Combat frame with
`RenderDevice::present` after this owner returns. Its waiting Scene branch
already does so in `ChapterSceneRenderer::EndFrame`. On a borrowed context the
device call retires `frameReady` without swapping the application window.
Skipping that call leaves resources unavailable for the next Update; adding it
inside this shared owner would duplicate presentation for existing consumers.
The ordinary save0-to-M01 route on 2026-11-12 passed successive Combat frames
through phase 4 after the adapter fix. Its next blocker was the real tutorial
modal input, not the device-idle guard; see `CHAPTER_MAINLINE.md` for receipts.
