# Public librw inverse fidelity gate

2026-11-09, current state: the public librw generic inverse now has a scoped
PAL4 PC24 arithmetic adaptation. The portable query accepts finite inputs with
finite inverse results through this same library method; non-finite inputs or
results reject explicitly. The initial unadapted failure below is retained as
the counterexample that motivated the change, not the current acceptance state.

## Current implementation and acceptance

`LIBRW_PAL4_INVERSE_ROUNDING` selects the PAL4 arithmetic in the existing public
`Matrix::invertGeneral` method. The library still owns the cofactor algorithm,
matrix flags and entry points; no game-side inverse is introduced. Other librw
builds retain the upstream branch. The numerical adaptation preserves explicit
negations, accumulation order and original binary32 store boundaries, including
temporaries whose exponent remains wider than binary32.

`detail/rw_pc24_arithmetic.h` contains the significand rounding already used by
the existing length/sphere compatibility code; the old local copy was removed.
Its arithmetic type preserves PC24 precision with a wider exponent, x87 invalid
operation indefinite values, and x87 quiet-NaN operand propagation. This is
operation-level emulation checked against actual x87 instructions; outputs are
not normalized or masked by the comparison tools. Signaling NaN inputs are not
claimed by that primitive corpus. The runtime facade rejects non-finite inputs.

The determinant guard needs a separate instruction-level correction. At
7652AF the original stores the determinant, then loads its raw bits into EDX
and uses `TEST EDX,EDX` at7652BF. Only +0 skips FDIV. -0 is nonzero as an integer
and takes FDIV, potentially producing infinity/NaN. The earlier “exact zero”
pseudocode interpretation was incorrect; ownership notes and IDA comments have
been corrected without changing the library classification.

| Independent check | Cases | Linux | Android x86_64 emulator |
| --- | ---: | --- | --- |
| Original SDK matrix corpus, including singular/extreme inputs | 5,632 | byte exact | byte exact |
| Expanded finite-input matrix corpus, flags0/1/2 | 32,768 | byte exact | byte exact |
| Actual x87 add/subtract/multiply/divide outputs | 34,368 | byte exact | byte exact |
| Actual six-DFF queries under scale/reflection/shear | 7,200 | byte exact to SDK | byte exact to SDK |

Expanded inputs include bounded general matrices, arbitrary finite binary32
patterns, sparse extremes and singular/near-singular matrices. Raw library
outputs retain NaN/infinity where the SDK does. `rw_math::Inverse` admits only
finite input/result cases, preserving finite +0-determinant fallback results
while rejecting non-finite -0-determinant examples. No source flags are changed
to avoid the generic branch. The clump-query caller checks actual Frame LTMs
and restores a real resource checkpoint after a nonempty sheared-root query.

Final evidence is under
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/`:
`inverse-public/pc24-bits-comparison.json` retains the pre-NaN-rule failure;
`inverse-public/librw-pc24-nan.bin`, `inverse-expanded/`, `pc24-arithmetic/`,
`inverse-android-final/` and `verified-scaled-inverse-2/` contain the final raw
outputs. The initial non-finite rejection fixture accidentally computed +0
determinant and correctly returned finite SDK results. The two-case independent
SDK proof in `inverse-nonfinite-{inputs,sdk}.bin` distinguishes it from the
corrected -0 fixture; the failed run is retained in `verified-scaled-inverse/`.

Five renderer/resource contracts pass (backend, borrowed context, effects,
actual actor callbacks and actual Q01 world/queue). Rebuilding exposed a missing
UV-dictionary dependency on the scene library; it now declares that dependency
directly, so the borrowed-context target links without relying on the full
backend's incidental libraries. The chapter contract completes all cleanup
checks but still returns1 for the historical117-pixel actor/composition gate.
Five chapter images and the actual Q01 world-player image are byte exact to the
prior build, with paired images and absolute RGB diffs. This does not close
original same-frame full-image or chapter1 acceptance.

Six actual Switch production commands pass syntax checks without ELF/NRO
output. Three NDK producers also pass ARM64 syntax checks using the actual
x86_64 build configuration with the target ABI explicitly changed; this is
not an ARM64 link, APK or phone-GPU result. Android PID22788 was preserved while
separate helpers ran. UI and Apple runtime validation remain outside this turn.
`inverse-compat-final-audit.json` binds these results to source/binary hashes and
the final Android ELF dependency audit. After the UV dependency fix, all three
Android helpers were relinked and all matrix/arithmetic/base/scaled datasets
were rerun against independent golden bytes in `inverse-android-closure-final/`.
The final dependency closure contains no Windows DLL and preserves the game PID.

## Independent boundary and inputs

`tools/librw_gl3_probe/matrix_inverse_contract.cpp` has SDK and librw builds of
the same numeric transport. It constructs numeric matrix bases/translation and
flags from identical input words, then calls only `RwMatrixInvert` or
`rw::Matrix::invert`. No optimization/reclassification of input flags occurs.
The SDK runs with original PC24 precision in the existing hidden 800x600 test
window. librw runs without a window or graphics context. Both builds disable
floating-point contraction; the oracle contains no inverse algorithm.

All 5,632 input matrices and their flags are in
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/inverse-public/`.
`comparison.json` retains exact output words and first counterexamples;
`difference-kinds.json` classifies differences without changing acceptance.
The deterministic inputs include finite diagonal scales, general matrices,
singular matrices, extreme magnitudes, and the two existing admitted flag paths.
They are controlled mathematical inputs, not captured game frames or proof of
whole-game equivalence.

| Input group | Cases | Different records | Different output words |
| --- | ---: | ---: | ---: |
| Diagonal, flags0 | 1,024 | 1,024 | 4,096 |
| General, flags0 | 2,048 | 1,011 | 1,211 |
| Singular, flags0 | 1,024 | 949 | 2,509 |
| Extreme finite inputs, flags0 | 512 | 371 | 2,368 |
| Identity flag branch | 512 | 0 | 0 |
| Orthonormal flag branch | 512 | 0 | 0 |

All diagonal differences are +0/-0 at numeric indices1/4/6/9. General-case
differences are exclusively translation indices12/13. Singular and extreme
cases have additional basis/output differences. No signed-zero normalization,
ULP tolerance or NaN normalization is used to produce a pass.

## Original evidence and next action

Read-only IDA bodies for `RW_MatrixInvert` and `RW_MatrixInvertGeneric` are
captured in `inverse-functions-ida.json`; `inverse-functions-canonical.json`
verifies them against canonical PAL4.exe. These are identified SDK routines,
not game functions to reconstruct. The original generic branch explicitly
negates selected cofactor expressions, has its own translation accumulation
order, and uses multiplier1 only when stored determinant bits are +0. Prior librw
uses algebraically equivalent expressions with different signed-zero and
accumulation behavior. The observed difference locations agree with those
boundaries, but that is not a full explanation of every extreme case.

The implementation above stays inside the user-authorized isolated numeric
compatibility/library boundary and preserves public library ownership. The
initial guard was not removed based on ordinary scale cases: primitive,
expanded-matrix and actual-caller checks were required first. Non-finite query
inputs/results remain unsupported. Dynamic morph, full original frames,
LocalFloat ownership and hardware gates remain open.

The initial oracle build failures (missing shared test include directory and
misleading loop indentation) are retained; both were repaired before results
were collected. That initial investigation changed diagnostic targets only; the
current numeric adaptation and its verification are described above. Neither
stage installs an APK, builds an NRO, migrates UI or advances reference processes.
