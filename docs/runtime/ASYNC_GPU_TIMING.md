# Nonblocking librw GPU instrumentation

2026-11-10. The librw desktop device previously ended one elapsed-time query
and unconditionally fetched GL_QUERY_RESULT during present. That call may wait
for queued GPU work. Diagnostic instrumentation must not impose that wait on
every rendered frame.

The backend now owns an eight-slot query ring. It polls completed queries in
submission order and reads a result only after GL_QUERY_RESULT_AVAILABLE is
true. When all slots are pending it skips that frame's GPU sample. It never
reuses an outstanding query, flushes/finishes the GPU, or waits for capacity.
Normal shutdown deletes all owned queries; confirmed context loss discards the
handles without issuing graphics calls. Allocation failure retires all queries
already allocated. CPU submission timing is collected even without GPU timers.

The ring and GL adapter are private to the librw backend. RenderDeviceInfo
continues to expose ordinary numbers; no native query types or graphics APIs
were introduced into game-facing interfaces. gpuRenderMilliseconds is the most
recent completed sample, which may belong to an earlier frame. timingSamples
counts completed samples, not rendered frames. A consumer must not assume one
new GPU measurement per frame or treat an unavailable measurement as zero cost.

The existing desktop-only capability gate remains. Android/GLES uses its
separate host disjoint-timer path; this change does not enable desktop query
entry points there. It is not a measured Switch FPS improvement. Explicit
frame capture still synchronizes for readback; ordinary instrumentation does
not. No render formula, game event order or UI was changed.

## Verification

Evidence directory:
`H:/PAL4/artifacts/librw-original-targets-20261107/async-gpu-timing-20261110`.

- The CPU driver contract fills all eight pending slots, refuses a ninth sample,
  refuses nested Begin, and forbids result reads before availability. An
  out-of-order-ready result cannot replace the oldest pending sample. It also
  checks complete query cleanup after partial allocation and zero API calls on
  confirmed context loss.
- The actual SDL/offscreen device runs24 ordinary frames without readback,
  then one explicit capture. GPU timers are available on the measured provider;
  nine samples complete before capture and eighteen by the final present. All
  480,000 RGBA clear pixels are exact. This establishes operation and delayed
  collection, not a throughput benchmark or a bound on driver availability calls.
- Actual original-CPK player/resource and original-CSB new-game first-dialogue
  probes pass on both SDL and Android/EGL. Each provider retains12 exact phase
  comparisons and31 exact prior-capture image comparisons, with unscaled pairs
  and absolute RGB difference images. These are same-provider regressions,
  not original-PC whole-frame acceptance.
- Android ARM64 and Switch compile the changed device translation unit with
  their actual target flags in syntax-only mode. No game APK, ELF or NRO package
  is generated. No original reference process input or writes occur.

Standalone CPU and SDL diagnostics are explicit targets in the GL3 probe build:

```text
ninja pal4_async_gpu_timer_tests pal4_async_gpu_timer_smoke
./pal4_async_gpu_timer_tests
SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy ./pal4_async_gpu_timer_smoke NEW_OUTPUT_JSON
```

Full first-chapter progression, original whole-frame/cross-driver equivalence,
complete ActorInstance child ownership/bounds/frame services, Switch hardware
acceptance and deferred Apple validation remain outstanding.
