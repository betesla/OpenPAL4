# fdlibm single-precision numeric kernels

Source: Ian Lance Taylor / Sun Microsystems, newlib newlib/libm/math/ef_acos.c,
revision 68fb42be469e1bfeaecaeaf15b3e73b4ea7c1fbc.

https://github.com/eblot/newlib/blob/68fb42be469e1bfeaecaeaf15b3e73b4ea7c1fbc/newlib/libm/math/ef_acos.c

The upstream permissive copyright/permission notice is retained in acosf.h.
This is an adaptation of that publicly licensed source, not a transcription of
RenderWare SDK implementations or original executable code.

Adaptations: C++20 namespace and bit_cast, inline constants, one templated sqrt
operand, noexcept, removal of obsolete K&R declarations and private fdlibm header.
The PAL4 scalar adapter supplies its already validated table square root.
Keep arithmetic order and float operands, disable contraction and fast-math.
No game clock, engine/device pointer, asset, or platform SDK is required.

Upstream file SHA256: 7b63d1cbdbab7a53569e6acc7a182721e31281c96d53a5a7b1b9b075907b4cdf.

The adapter is limited to the existing 2026-11-05 approved numeric boundary;
public SDK callback observations remain independent acceptance oracles.

## Reduced sine kernel

`sin_kernel.h` adapts the zero-tail polynomial from newlib/libm/math/kf_sin.c
at the same revision:

https://github.com/eblot/newlib/blob/68fb42be469e1bfeaecaeaf15b3e73b4ea7c1fbc/newlib/libm/math/kf_sin.c

Upstream SHA256:
`95c33e554946eaa08255355e5241db4299c816a84d57a5f87fae59eb58445f95`.
The permissive Sun notice is retained. Adaptations: C++ inline namespace, named
float constants, zero-tail branch only, no range reduction, exception-generation
shortcut or nonzero-tail branch. This deliberately evaluates the polynomial even
for tiny/signed-zero inputs, matching the public reduced-sine numeric boundary.
It is not a replacement for generic system sin, and does not change Frame angles.
HAnim's shortest-arc interpolation uses angles from zero to approximately pi/2;
the public SDK oracle and real ANM sweeps remain the acceptance gates.

The prior double-sin implementation matched the then-tested real assets but
failed 180 controlled quaternion components. Public RtQuatSlerpCache observations
showed exact angle words and different sine-dependent scaling, motivating this
separately licensed kernel. Historical failed reports remain in the evidence
directory; do not infer a passing test until the strict callback reports pass.
