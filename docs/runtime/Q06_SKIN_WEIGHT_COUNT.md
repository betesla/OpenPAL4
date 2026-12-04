# Q06/QN05 Skin influence packing

## Original evidence and defect

The Q06/QN05 default NPC diagnostic omitted shadows and did not reproduce the
failure. The original-shadow batch did: MN002, model 102, Atomic 7 in
102_shadow.dff has 131 hierarchy bones but only six used bones
`[123, 5, 128, 15, 2, 3]`. Its declared maximum influence count is two.
Two of its five vertices retain nonzero fourth-slot exporter data referencing
bones 4 and 14. These inactive slots are absent from the used-bone list.
There is no split-skin remap on this geometry.

The matching SDK documents a zero-terminated weight prefix. The original node
at 0x799AD0 dispatches this geometry to the two-weight kernel at 0x799160.
All 688 bytes of that kernel match both the original PAL4.exe and the matching
SDK skind3d9generic.obj. Live IDA bytes also match the executable on disk.
The reference executable SHA256 is
`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`.
No original process input, restart or memory write was used.

The validation-only Win32 target `pal4-skin-weight-count-sdk` calls that matched
nine-argument cdecl kernel on all five captured vertices, with controlled
matrices. Original tails, zeroed tails and poisoned tails (NaN, 1234 and index
255) yield byte-identical output. The private SDK ABI and original Windows
libraries are confined to this oracle; portable runtime targets do not link it.

## Production boundary

librw GL3 now validates only the effective prefix, bounded by numWeights, and
packs inactive VBO weights and indices as zero. Effective weight bits and compact
bone mapping remain intact. Source Skin weights, indices and usedBones are not
modified. Weights are not normalized, the palette is not enlarged, and matrices
and shaders are unchanged. Vertex scans happen during instancing; per-frame
matrix upload does not add a vertex scan. This is a library GPU-input adapter,
not a second private skinning implementation in gameplay code.

## Verification and remaining gates

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/q06-skin-palette-20261110/`.
See original-byte-proof.json, sdk-result-final.log, images-final.json and
final-audit.json for exact inputs, results and identities.

Model 102 main/shadow GPU readback covers 104 + 77 = 181 Skin Atomics,
checking effective weight words, inactive slots, index mapping, matrix uniforms
and source immutability. The existing twelve-model DFF stream suite passes.
Q06 shadow batch covers both synthetic and original modes, independent controls,
cancellation, retry, commit and continuation. SDL, native EGL and Android each
pass two Q06 NPC/Frame Engine-recovery cycles, 24 rejection checks and CPU-owner
destruction cancellation. There are four NPCs and three shadow owners; one owner
is deliberately hidden. Only two populated masks per cycle are captured. The
hidden owner is covered by Frame/resource-state checks, not a third mask image.
This Q06 diagnostic coordinates NPCs and Frames; it does not exercise every
ChapterHost owner or prove a populated whole-chapter handoff.

The original-CSB first-scene ChapterHost and twenty original M01/M02 monster
regressions pass their lifecycle/state checks. In total, 54/54 same-provider
before/after or independent-control RGBA pairs are exact. Each pair has an
unscaled side-by-side PNG and an absolute RGB subtraction PNG. Against the prior
accepted output, only 9/24 historical pairs are exact; 15 differences remain
failed visual regression gates pending original-renderer checks. An isolated
diagnostic archive reinstating four-slot consumption reproduces all 22 historical
monster images exactly, attributing those monster changes to the packing fix.
Both historical ChapterHost images still differ with that archive, so their
cause is not established. No production source/object was replaced for this
experiment; its archive, commands, source and results are retained separately.
Q06 cross-provider images remain 0/4 exact. No baseline replacement, tolerance,
masking, alignment or rescaling is used to pass these gates.

Android ARM64 syntax passes for the GL3 source and NPC diagnostic; actual Switch
devkit syntax passes for the GL3 source. No game APK/NRO build or installation
was performed. Apple and Switch hardware validation remain pending.

The old Q06 palette abort is resolved in these diagnostics. Original-EXE
whole-frame acceptance, first-chapter mainline completion, cross-provider image
parity, simultaneous populated NPC/player shadows, populated UV float-word
coverage and abrupt unnotified context loss remain open. Historical failed runs
are retained; a GDB stop at the old abort site is not a successful native exit.
