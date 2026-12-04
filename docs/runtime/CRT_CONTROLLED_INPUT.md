# Controlled CRT input comparisons

`GameplayCrtRandom` defaults to the existing CRT15 engine and platform time
source. For explicitly requested same-input diagnostics it can reuse the
original observer's `pal4::ComparisonCrtInput` boundary. This supplies a fixed
15-bit input to game consumers, independently of the engine's raw sample.
It does not replace actor, camera, script, inventory or battle results.

The application must call `SetTracing(true)` and then
`ConfigureComparisonInput(value, true)` before any `Time`, `Seed` or `Next15`
use. Values are restricted to 0..32767. Configuration is immutable for that
owner, and tracing cannot be disabled while it is active. Late configuration,
missing explicit scripted mode and missing tracing fail without changing the
owner. Ordinary applications never call this API.

Each call still advances the real standard-library engine exactly once.
Seeding and time reads retain their normal behavior. Reports identify
`comparison_input.enabled/value`; bounded trace entries distinguish the raw
sample (`raw_value`) from the input actually returned to the consumer (`value`).
Raw engine state is not evidence of equal consumer input in this mode: it can
differ when platform time seeds differ. A controlled comparison must establish
the actual input configuration on both sides and compare the resulting game
behavior. Natural-mode raw state comparisons remain separate and must not be
silently bypassed. PAL4's custom combat MT is also a separate generator.

The PC observer already supports the same class through the explicit
`PAL4_COMPARE_CRT_INPUT`, `PAL4_COMPARE_SCRIPTED_INPUT` and
`PAL4_COMPARE_CRT_TRACE` environment options. Android's launch configuration
must apply its matching opt-in before loading any effects, rather than changing
an existing particle system after its first dialogue.

## Validation and current boundary

The focused owner contract checks the original default golden sequence, zero
seed and reseeding, actual shared consumers, traced raw/applied samples, rejected
late/invalid setup, and raw state/count equality against an uncontrolled engine
across three seeds and 768 draws. Host Debug build and execution passed on
2026-11-13. Android integration and runtime validation are separate checks.

A preceding real-game experiment seeded both held first-dialogue engines with
1, then advanced matching 17ms frames. The first two states matched; frame 3
consumed 51 cumulative original draws and 72 Android draws. This does not prove
a generator defect: their existing particle values/ages were not reconstructed
by a mid-session seed. The diagnostic stopped at that first divergence without
confirming dialogue. Evidence is in
`H:/PAL4/artifacts/android-pc-newgame-20261113/crt-controlled-boundary-01/`.

Subsequent build9/build10 sessions configured the actual seed epoch before
NewGame, with constant CRT return values disabled. Their whole-frame hold
exposed a text-property mismatch: the portable CEGUI window stored only revealed
characters, while the original stored the whole source. Fixing that boundary
removed six frames and 141 random draws, leaving 269 extra particle draws in
build10. See CHAPTER_MAINLINE.md and the replay07 verdict for current evidence.
Common seeds still do not establish equal consumer timing or arbitrary effect
task-clock inputs. No full chapter or Switch acceptance is implied.
