# OldTV GPU pass

## Verification (2026-11-12)

The original 519-byte FX was read from `2d.cpk` with the production package
reader (SHA-256 `2de707e772a8d2385be83b9452ea3c8b8ba5c8274090f6b4635b6fbc3cc31d9c`).
The matched D3DX compiler's ps_1_1 bytecode folds the color coefficients to
`(1.35, .75, .375)`. The original device clamps the constant red component to 1;
the naive floating-point formula failed with maximum RGB error 66.
The translated pass preserves this clamp. At 800×600 the controlled D3D9/GL
comparison has maximum RGB error 1, mean RGB error 0.0305639, 43,920 differing
pixels and exact alpha. **Strict RGBA equality is false.**

Evidence: `H:/PAL4/artifacts/combat-mainline-20261111/oldtv-chapter-cpk-comparison-20261112/`.
The comparison includes side-by-side frames and absolute RGB difference images.
The real CPK/CPU owner/GPU composition contract also passed UI-after-CG,
stop/replay, graphics suspend/resume and late-bound game-data directory cases.
These are controlled host checks, not complete chapter or Switch acceptance.

Known composition difference: original PC paired evidence in
`game/ports/windows_rw/renderware/cave_memory_npc_end_wait_native.md` records OldTV
tinting dialogue/portraits as well as the world. The current portable composition
draws UI afterwards. The green-UI contract proves that current composition order;
it does **not** prove original UI color equivalence. Whole-frame original
composition remains open in addition to the one-level shader rounding mismatch.

`LibrwOldTvPass` renders a caller-owned capture texture into the currently
bound framebuffer and viewport. The caller must capture the world first, draw
this pass before native UI, and ensure the source is not attached to the draw
framebuffer. The texture's filtering and addressing are supplied by the
caller. Initialize and release with the owning context current; use `Abandon`
after context loss. The pass restores the raw GL state it changes.

`oldtv_oracle.cpp` accepts an 800 by 600 top-down RGBA8 input and writes a
top-down RGBA8 output for comparison against the original D3D9 effect. The
shader uses the original compiled ps_1_1 constants, including the constant
register clamp on the red multiplier. Exact GPU rounding and sampling remain
subject to bytewise comparison. This pass alone does not bind the script service,
manage activation, load the effect asset, or capture a scene.
