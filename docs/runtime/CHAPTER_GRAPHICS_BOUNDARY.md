# Chapter graphics composition boundary

`ChapterHost` holds shared chapter state and a private `ChapterGraphicsServices`
owner, which is an optional, platform-free interface.
Its public header no longer imports `GlesRenderer`, `GlesOverlay` or
`SceneMultisample`, and gameplay code no longer calls these concrete classes.
The primary 3D entry remains `ChapterSceneRenderer` through `RenderBackend`.

The existing compatibility renderer and presentation resources are defined only
in `pal4/graphics/chapter_host_graphics.h`. Platform composition and diagnostic
tools explicitly include that adapter. The CEGUI renderer and UI behavior are
not migrated. World/player compatibility uploads, environment/NPC/GOB resource
handling and effect-cache retirement move into `chapter_host_graphics.cpp`;
shared chapter code calls functions with only `ChapterHost` and `Scene` inputs.
No material, animation, clock or shader algorithm changes in this extraction.

The owner is bound once by platform composition, cannot be replaced while live,
and is absent during CPU-only startup. Absent ownership means no compatibility
resources exist to retire; requested world/player uploads still reject rather
than pretend to draw. The GLES accessor creates the actual adapter on first
platform use and rejects a foreign adapter. Chapter destruction abandons native
names before member teardown, preserving the existing rule against deleting old
context names against a later context. Normal live-context paths still explicitly
release resources; Android still abandons/reuploads through its context lifecycle.
`Abandon` may access borrowed chapter state at that point; the provider destructor
must only retire its own data because chapter members are destroyed before it.
The chapter-host target is now built independently of `PAL4_ENABLE_GLES`.
`graphics_services.cpp` implements its lifetime and dispatch without a
native API. `pal4_chapter_gles_graphics` holds the concrete implementation and
links GLES only when enabled; Android, Linux and Switch composition explicitly
link it for their existing compatibility/presentation paths. This supersedes the
preceding stage's GLES-gated chapter host. It does not claim a complete GLES-free
UI application or Apple platform project.

`render_public_header_test.cpp` now rejects concrete compatibility types as well
as native API headers. Its conflicting type aliases intentionally fail if any of
the three compatibility classes leaks through the public include closure. The
previous header is checked as a negative baseline, and compiler dependencies are
recorded separately. Runtime regression must also cover real menu/new-game and
Android context retirement/recreation; a header-only pass is insufficient.

Current evidence directory: `H:/PAL4/artifacts/librw-core-host-20261107/`.
The preceding extraction stage is retained at
`H:/PAL4/artifacts/librw-host-layer-20261107/`. Acceptance is reported by each
stage's final integration audit, not by this design description. Full
original visual matching, first-chapter gameplay, physical-device runtime and
Apple platform support retain their existing verification gaps.

The preceding extraction stage passed: 23 SDL rendering cases, Linux actual
menu/new-game smoke, 20 monster and 32 shadow-mask images unchanged, two shared
whole-manager images unchanged, affected ARM64 modules plus four Android ARM64
application-source syntax checks, and eight distinct Switch/SDL source syntax
checks. No application ELF/NRO was built. Current Linux dynamic dependencies
resolve, and Linux/Android dynamic tables contain no Windows DLL dependency.
Q01 original/port pair and absolute RGB difference remain at MAE
1.6097159722222223/255; this does not establish full visual acceptance.

The asset-free APK was installed and read back with an identical SHA256. Actual
API35 x86_64 menu/new-game reached the N01 first dialogue, with nine original CPK
hashes unchanged. HOME/resume retained the same process, recreated EGL and
preserved paused game state and exact pixels; a single step then rebuilt/drew
one real frame. Runtime error snapshot is inactive and gl_error is zero.

The first context verification exposed a diagnostic observation race: a queued
step completed between separate frame/playback snapshot reads. The saved failed
run already showed exactly one actual update, but the verifier had retained an
older frame boundary. `wait_ready_frame` now waits for the requested minimum
boundary without resending input; the existing exact +1 boundary/update checks
remain. Two focused regression tests and a new actual context run pass. Failed
evidence remains under `context-verified`; final evidence is `context-final`.

## CPU-only chapter library continuation

Evidence directory: `H:/PAL4/artifacts/librw-core-host-20261107/`.
With `PAL4_ENABLE_GLES=OFF` and librw's NULL backend, the actual chapter library
and two chapter test executables compile/link. Graphics-service ownership,
unbound upload rejection, empty-resource retirement, controller/loading/script
lifecycle, and original CPK M01 staging/rejection plus original new-game script
ownership contracts pass. The actual binaries' dynamic tables contain no GL,
EGL, SDL or Windows DLL dependency. Missing nonempty gameplay services still
reject, so this is not entry into M01 or first-chapter acceptance.

These CPU contracts now exercise the same chapter target as platform entry
points. The lifetime probe supplies no GPU behavior and throws if asked to
render; it is a test for borrowed dependency retirement, not a product fallback.
The existing GLES adapter retains its real upload/draw/cleanup implementation.
Platform rendering and real context recovery require separate final checks in
the new evidence directory; CPU-only success cannot replace them.

Those final checks now pass for this continuation: 23 SDL rendering cases,
Linux menu/new-game smoke, unchanged 20 monster/32 mask/two whole-manager
images, unchanged fixed Q01 original comparison, Android x86_64 actual first
dialogue plus same-process EGL recreation/exact pause pixels/one real update,
affected ARM64 chapter-library compilation and five application-source syntax
checks, and seven Switch source syntax checks. The installed asset-free APK
hash matches the installed-package readback, all nine original CPK hashes match, the active
error snapshot is false and gl_error is zero. No Switch application was built.

## Profiling boundary follow-up (2026-11-10)

The legacy EGL/GLES timer is now a graphics adapter
(`pal4/graphics/gles_profile_gpu.h`), used only by platform entry points and
its driver mock. Portable frame profiling remains numeric and imports no
native graphics API. The CPU-only public-header test rejects accidental
GpuTimer/GpuScope reexports into the portable profiling namespace. See
[network profiling](NETWORK_PROFILING.md) for target checks and evidence.
This relocation changes neither rendering/UI algorithms nor game progression.
