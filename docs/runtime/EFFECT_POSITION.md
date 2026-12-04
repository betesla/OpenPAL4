# PositionTask portable integration (2026-11-10)

The adapter reuses the existing PC/shared PositionTask constructor, configuration,
Start/Update/Stop and GomTask scheduling. Billboard position writes reach the
actual shared EffectSystemObjectF transform consumed by librw. Its task-facet
queries use the shared class resolver: PositionTask is at offset24; face and
model-control capabilities are absent. Other target classes remain unsupported.

EffectRangeRandom owns the original EffectRandom game state independently from
the CRT stream and delegates draws to the shared implementation. Zero-width
ranges still consume draws. General nonzero x87 range output parity is unproven;
the current H_078 has zero rotation bias and no rollback.

Original CPK H_078 contains six objects and twenty tasks, including two Position
tasks. Linux and Android x86_64 isolated runs both complete after57 updates at
1/60; exactly two billboards move. Their per-frame local/model positions, sequence
report, RNG report and result are byte-identical. Configuration consumes six
effect-range draws and no CRT draws. Seed1 ends at3531856771. The real starting
Y is30 and ending Y70; the other three billboard positions remain unchanged.
Four existing shared Position/config/random/slot tests pass. Seven affected
production units pass Switch and Android ARM64 syntax checks.

Historical boundary before the duplicate-instance repair: Linux and Android controlled maze continuations both reached func2002 instruction989, after
4011 draws,20 dialogue records/40 confirmations and2002 movement records.
Their composition, movement and dialogue receipts match byte for byte.
They fail while activating Jeffect003/H_080: invalid Dialog object reference.
H_080's original ObjectList repeats tdt twice and tdt2 twice. The current adapter
resolves names to the first slot but requires references to equal the current
slot. Correct template-to-instance allocation must be established against the
original implementation; weakening this invariant would not establish ownership.

This is controlled original-asset composition, not original-PC numeric parity,
normal-route acceptance, playable combat or Switch-device validation. No APK/NRO
was built. Evidence: H:/PAL4/artifacts/switch-effect-position-20261110/.

The duplicate-instance failure is superseded by [EFFECT_INSTANCES.md](EFFECT_INSTANCES.md).
