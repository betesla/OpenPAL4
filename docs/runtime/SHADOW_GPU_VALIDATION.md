# Shadow GPU validation on existing devices

2026-11-09. This is component validation against the matching RenderWare SDK,
not original-game same-frame acceptance or chapter shadow activation. The
original game projection functions remain shared and unchanged. No UI migration
or application APK/ELF/NRO build is part of this step.

## Executable paths

The same fixture source builds as `pal4_shadow_projection_gpu_sdk` (Win32
matching SDK), `pal4_shadow_projection_gpu_contract` (Linux SDL GL3) and
`pal4_android_shadow_projection_gpu_contract` (Android-owned EGL GL3). Android's
target is EXCLUDE_FROM_ALL. It uses an independent silent800x600 ES3.0 pbuffer,
does not restart or send input to the paused game, and retires GPU objects before
the native host context. ES3.1 context creation failed on the current emulator;
ES3.0 is the existing supported backend minimum and succeeds.

`NEW-directory [--solid-edges|--nearest-sampling]` saves raw RGBA frames,
per-case inputs/counters, and actual view/projection matrix words. Portable
providers also save device identity and the verified64x64 mask readback. The
default mode retains the original linear filtering. The two optional modes
are diagnostic isolation and never change chapter/runtime filtering or geometry.

Run `compare_shadow_projection_gpu.py REFERENCE CANDIDATE NEW-directory` for
strict comparison. It requires all eight corresponding case records/counters,
exact800x600 RGBA byte lengths, and emits unscaled1600x600 side-by-side plus
800x600 absolute RGB difference for every case. Alpha differences also fail the
gate. JSON records are compared as structured values (Windows CRLF versus Linux
LF is not a data difference); both metadata file hashes are retained. No pixel
alignment, masking, tolerance or baseline substitution is performed. Exit1
means mismatch, not successful acceptance.

Three adversarial checks pass: an alpha-only byte change fails despite a black
RGB difference image; truncated RGBA fails before a verdict; mismatched mode
metadata rejects comparison. The rejected highp experiment also provides a
positive8/8 exact check of the comparison path.

## Measured results

| Provider | Original linear mode | Solid-only edge sweep | Nearest diagnostic |
| --- | --- | --- | --- |
| Linux Mesa D3D12 / RTX4080 SUPER | 6/8 exact | 6/8 exact | 6/8 exact |
| Linux Mesa llvmpipe | 3/8 exact | 6/8 exact | 4/8 exact |
| Android ES3.0 SwiftShader | 1/8 exact | 6/8 exact | 3/8 exact |

Each table entry is a strict eight-case SDK comparison, not a combined pass.
Every complete gate is currently failed. All providers complete actual draws,
state/reentry guards and resource retirement.

The edge sweep draws only a solid plane using public Im3D APIs, with Y offsets
-0.75,-0.5,-0.25,0,0.25,0.5,0.75,1. All providers match at the six fractional
offsets and differ by64 pixels at the two integer offsets. SDK coverage at zero
offset is rows268..331; portable coverage is269..332. Thus this defect reproduces
without the shadow adapter, query, projection UV, mask or blend. It is isolated
to the basic transformed solid/raster boundary; precise GPU cause is still open.
Existing independent64x64 clip-space D3D9/GL half-pixel tests passed, so there is
no evidence for reversing the global projection correction. No geometry shift
or changed fill policy has been introduced.

Android's default linear results have RGB mismatch counts
1750,2775,2775,3014,0,1957,942,936. Outside the solid-plane edge cases, maximum
channel error is5. Nearest filtering makes full-intensity cases0 and5 exact,
but half-intensity/mode1 still differ. This separates a sampling-sensitive
component from residual color/interpolation/blend behavior; it does not prove
which specific GPU operation introduces every difference. Production filtering
remains the original linear mode.

An isolated highp-sampler declaration experiment changed zero output bytes on
all eight Android cases. Its source is archived as rejected diagnostic evidence;
the option and shader clone were removed from maintained code. No librw shader
precision modification is justified by this experiment.

## Input and safety corrections

The original test-only upload used GL_RGBA into a GL_RGB8 mask. On the current
emulator translator it completed without a reported GL error but read back
black RGB. Explicit packed RGB upload now matches the opaque target format and
passes full RGBA input comparison. This corrects the fixture; it is not evidence
that a production game texture loader was repaired. Failed input runs remain
preserved, and no output from them counts as projection acceptance.

The square feedback test now selects the actual64x64 source as the current
target and requires rejection specifically for feedback. The earlier800x600
current-target test was rejected first as non-square; it did not isolate the
feedback branch. Idle, missing-query, non-square, query-exception recovery,
unchanged failure counters and callback capture/frame/nested-call rejection
are tested independently. Mask seeding occurs after guard tests so their
controlled clears cannot contaminate image inputs.

Android helper dynamic dependencies are only libEGL, libdl, libm,
libc++_shared and libc. This proves this helper has no original Windows DLL
dependency; it is not a whole-application dependency audit. Public portable
header syntax verification also passes without graphics/OS include directories.
The new GPU helper passes an additional NDK ARM64 syntax check using its actual
producer command with the target changed to ARM64. It was executed only as
x86_64 on the emulator; this is not an ARM64 runtime or complete application
link claim.

## Evidence and next work

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-projection-gpu-android-20261109/`.
The runs/comparisons JSON files retain commands, exit codes and paths. Provider
captures live in sibling `shadow-gpu-{sdk,d3d12,llvmpipe,android}-{mode}-20261109`
directories. Every exported comparison includes its absolute RGB difference.

Resolve the underlying integer-edge and sampling/color boundaries without
altering original geometry or weakening image checks. Then validate the actual
actor-mask owner and projection together, actual world BOX traversal, original
EXE same-frame output, chapter runtime and device recovery. The BOX compatibility
extension was approved by the user on2026-11-09; query implementation and numerical validation now pass separately. Actual Q01
mask-to-world GPU integration also runs; see [SHADOW_WORLD_INTEGRATION.md](SHADOW_WORLD_INTEGRATION.md).
Its Android image gate remains failed. Switch syntax evidence
from the preceding step is retained; no new Switch application/device result is
claimed. Apple build/device verification remains deferred per the user's answer.
