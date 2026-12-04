# Ordinary SDL combat seed audit

This documents a seed initialization entry point, not a complete replay or
runtime-equivalence claim.

## Current path

`ports/sdl_game/factory.cpp` owns one `RandomNumberGenerator`
and one `CombatSkillSystemOwner` in the factory implementation. An optional
factory seed supplies the owner's time source; an absent value uses its default
clock. The cold bootstrap
calls `ChapterCombatColdOwner::GetSkillSystem()`, which calls `skills.Construct()`.
The singleton factory eventually calls `SkillSystemLifecycle::Construct`; its
event registry initializes the random generator with
`SeedRandomNumberGenerator(TimeGetTime())` (`src/skill_system_event_registry.cpp`).

The portable owner defaults its `TimeSource` to `steady_clock` milliseconds,
truncated to `uint32_t`. Its seed callback calls `random.Seed(value)` and stores
that same value in `owner.seed`; `Seed()` exposes it. Thus the actual value is
retained in memory after successful initialization. The factory exposes it in
`CombatInputObservation` and writes it once to the host trace when first observed
constructed, together with the then-current RNG index. That index is not
necessarily the index immediately after seeding. Before
construction, the default field value zero does not prove initialization; a
failed construction may also have reached the seed callback. Report it only
alongside successful construction/lifetime status. `Construct()` uses a
singleton and can return an existing instance, so record the initialization
occurrence rather than assuming every battle starts a new stream.

## Initialization boundary

Ordinary construction with an absent optional test seed uses the existing clock.
The SDL bootstrap may pass `optional<uint32_t> combat_seed` to the factory.
At factory construction, a present value, including zero, becomes a
`CombatSkillSystemOwner::TimeSource` returning that value; pass an empty source
when absent. This reaches the existing event-registry initialization, including
the original `Seed` call and ordering. It does not write or restore an RNG's
intermediate state. Never reseed per frame or immediately before an action.
The option must be set before the owner's first construction and its scope and
lifetime should be explicit. Existing focused owner tests already inject a
constant clock and assert `Seed()`; a factory/bootstrap integration test should
assert the value observed after successful cold initialization, including zero,
default-clock behavior, singleton reuse and an invalid configuration path.
Compare a bounded sequence from two fresh owners with the same seed and call
order, plus a different seed; this establishes only that stream's initialization.

For diagnostics, the optional observation contains the actual `skills.Seed()`
after successful construction. The field is the initialization value,
not current state and not a promise that a later battle begins at draw zero.
Record generator/version and, where available, draw trace or index separately.
Do not infer a seed from current index or overwrite state to mimic a replay.

## Limits of replay

`RandomNumberGenerator::Seed` expands the seed to 624 words and resets the
index. Equal initial seeds produce equal values only with the same implementation
and identical subsequent draw order. Inputs recorded by wall time or frame count
are not demonstrated equivalent. In particular, strict same-input reproduction
also requires controlling or recording:

- Initial save, party, inventory, combat setup, scripts, data assets and code
  version, and any RNG draws before the observed encounter.
- Frame elapsed times, simulation update count, pauses, scheduling, input event
  ordering and the precise update at which each command is consumed.
- All consumers and order of draws, including effects, AI, asynchronous or
  platform events, and any singleton reuse across battles.
- The independent `ChapterHost::crt_random` stream: `GameplayCrtRandom` owns a
  VC6-style engine and a separate time source, defaults to `time(nullptr)`, and
  may be reseeded by consumers. Its snapshot/trace reports seeds and draws; the
  combat skill seed does not determine it. Monster callbacks and effect playback
  consume this host stream in the inspected SDL/runtime path.
- The separately owned `EffectRangeRandom`, whose default construction consults
  its own clock, plus any other random or clock sources not yet audited.
- Platform/compiler floating-point behavior, resource loading and observable
  side effects that can alter branch decisions or callback order.

Recording the actual seed is useful evidence for investigating divergence. It is
not sufficient evidence of deterministic battle replay or original-game parity.
No build or runtime test was performed for this audit.
