# SDL movie and librw graphics handoff

The normal NewGame diagnostic with actual SDL Media exposed a first-arena
failure after skipping both opening movies: `original actor shadow mask: GL
error 1282`. GL error checks before scene advancement were clean. A separate
owned-context test reproduced the same invalid operation after valid foreign
GL calls, including `glUseProgram(0)`, between completed frames. librw still
cached its prior shader and consequently omitted the required bind.

An owned context can be shared with a movie renderer. Context ownership alone
does not establish exclusive GL state ownership. The existing active-frame
`resumeAfterExternalDraw` contract stays unchanged, including its idle rejection.
`RenderDevice::restoreAfterExternalRenderer` adds an explicit idle/active
handoff. The librw device reuses `rw::gl3::restoreDeviceState`; an active frame
uses the existing resume path. It does not clear the target, advance simulation,
present a frame or discard GL errors. Unsupported devices report failure.

SDL Media now restores the backend after mpv context creation, video rendering,
and retirement (skip, EOF, cancellation and cleanup). Legacy raw GLES without a
ChapterSceneRenderer has no librw cache to synchronize. Game/script completion
remains owned by the actual media operation; restoration does not complete a
movie token or change gameplay state.

The owned-context contract fails without recovery (`RGBA framebuffer capture:
GL error 1282`) and passes with recovery, with identical 800x600 RGBA before and
after and unchanged frame counters. The existing framebuffer contract also
passes active-frame handoff, retained depth, borrowed target ownership and
window-target restoration. Evidence is in
`H:/PAL4/artifacts/switch-librw-test-20261110/idle-handoff-*` and
`external-framebuffer-root.log`; `idle-handoff-with` includes unscaled originals,
a pair and an absolute RGB difference image.

These are WSL offscreen tests with software rendering, not physical GPU or
Switch performance measurements. The subsequent actual-media normal NewGame
run `normal-route-m01-20261111-recovered` passed the first scene load, entered
M01 and reached the actual registered-Combat readiness failure at step15011.
This resolves the observed first-load boundary in that host route; it is not
playable Combat or device acceptance. A
report-time SIGSEGV in an earlier diagnostic build is also retained separately;
RenderDevice's new virtual method requires consistent recompilation of its
consumers, so mixed-build diagnostics cannot establish a gameplay crash cause.
