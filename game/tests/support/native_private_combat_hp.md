# Private combat replay aids

The native test executable exposes isolated replay messages only when the
private scripted-play gates in `native_private_combat_hp.h` all pass. Enemy HP
reduction requires the exact current monster roster and writes a readback
receipt; the battle still has to produce its own attacks, result and rewards.

The survival message `0x852f` also requires `PAL4_PRIVATE_COMBAT_SURVIVAL=1`
and the hidden-play gate. Place the exact current player roster in
`runtime/combat-survival-request-<nonce>.txt` and pass the unused nonce as
`wParam`. The runtime writes `runtime/combat-survival-receipt-<nonce>.txt`.

- With `lParam=0` in battle state 3 or 4, living players recover to their
  current maximum HP. The receipt records the original and resulting HP.
- With `lParam=1`, `PAL4_PRIVATE_COMBAT_DAMAGE_FLOOR=1` and battle state 1–4,
  the request arms a floor of 1 HP for that battle roster. It leaves HP as-is
  when armed. A living player whose HP would reach zero through the combat
  property chain instead reaches 1. The runtime logs the actor address,
  previous HP, proposed HP and applied value for each bounded write. The
  binding expires when the battle actors retire.

Both modes leave dead players, maximum HP, enemy behavior, and settlement to
the normal game rules. Record the actual attacks, outcome and inventory
changes separately from the test intervention. Only the private test harness
can bind the damage floor.
