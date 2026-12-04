# Wine camera arithmetic adapter

Upstream: Wine 10.0, commit `b073859675060c9211fcbccfd90e4e87520dc2c2`,
[`dlls/msvcrt/math.c`](https://github.com/wine-mirror/wine/blob/b073859675060c9211fcbccfd90e4e87520dc2c2/dlls/msvcrt/math.c).
Upstream file SHA-256:
`a76e73328a22a731aceba7648b61c7b4b791db392fbc3ed1739eba0a4ae94ac3`.

The original copyright and permission notice is retained in `asin.h`.
Wine's LGPL-2.1-or-later terms remain in force; they are not replaced by the
project's GPL-3.0-or-later license. The complete upstream `COPYING.LIB` is
included, SHA-256
`e237fa56668030e928551ddd60f05df5fe957f75eab874bbd017e085ed722e7c`.
These terms allow combination with this GPL-3.0-or-later project while retaining
the library's notices and applicable source/relink requirements.

## Adaptation and scope

Wine's public i386 `x87_asin` builds `(1-x)*(1+x)`, takes its square root and
applies `FPATAN`. The adapter retains that operation order, uses explicit
binary32 intermediates, and calls public standard-library `sqrt` and `atan2`.
It does not copy Microsoft's CRT, use x86 instructions, change the global FPU
environment, or replace the default C++ runtime. Contraction and fast math must
be disabled by the consuming target.

The intended consumer is the existing PAL4 camera orientation math interface
under the original process's observed 24-bit precision and round-to-nearest
arithmetic. The camera's existing finite-angle branch selects this boundary;
the adapter is not a replacement for arbitrary CRT calls or floating-point
exception behavior. Outside the open interval `(-1,1)`, including NaN, it
delegates to the host public `asin` API. NaN payload equivalence is not promised.

Initial provenance evidence: a separate Win32 diagnostic executes the public
Wine x87 sequence and compares it with public MSVCRT math with SSE2 disabled.
The observed original game's two quaternion inputs agree with that reference;
4096 bounded inputs and 14 boundaries also agree for the binary32 adaptation on
the diagnostic host. The actual `asin.h` then matched all 4112 reference vectors
on Android x86_64 (NDK 27.2.12479018 / Clang 18.0.3) and Linux x86_64 (GCC
13.3), using strict floating-point options. The independent contract and
reference provenance are in `fresh/ports/tools/wine_camera_math_contract/`.

`CameraTrackGeometry` supplies this Arcsine implementation through its existing
orientation-math interface; its Arctangent2 still calls the existing public
standard-library API. The generic host orientation math and Win32 native CRT
adapter are unchanged. A Win32 Release run of the actual MC001 CPK completed
both records in 96 frames and matched the held original game's angle, eye,
target and distance words. Evidence:
`H:/PAL4/artifacts/android-pc-newgame-20261113/camera-wine-pc24-host-validation.json`.
Those observations do not establish arbitrary-input equivalence, complete
chapter behavior or Switch device validation. Actual APK integration remains
a separate acceptance step.

Earlier diagnostic reports for the algebraically equivalent `1-x*x` formula
are invalid as tests of Wine's operation order and are retained only as failed
candidate history. The control-word mask preserves the existing precision
bits; it does not unconditionally load `0x037f`.
