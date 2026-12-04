# Chapter monster Player view

`PlayerRoster::ActorIdentity` is the existing Scene Player logical domain used
by movement and script-walk consumers. It derives the original portable handle
from the live roster index; it is not an x86 pointer or an `ObjectMemory` image.
`MonsterPlayerView` uses this owner by default. The controller's original-image
word 1 uses its separate `index + 1` convention; the view validates it against
the live selected index before translating to the Scene identity.

An optional resolver supports a different caller-owned identity domain. It must
remain valid while monsters retain targets and return zero for unregistered
players. The view re-resolves on each access, rejects duplicate nonzero IDs,
and rejects missing controlled identities and stale target IDs. The gameplay
owner checks player identities against live monster manager identities during
binding and subsequent calls. It does not map a fabricated actor image or claim
that arbitrary identities are accessible through `ObjectMemory`.
Player action, turn, lock, placement, rotation and ready adapters also obtain
their Player identities from the roster. Their manager and component handles
remain local adapter values. An alternate view resolver does not migrate those
consumers; ChapterHost should use the roster domain until they are moved together.
Roster IDs are reused for the same slot after `Clear` and `Prepare`; they carry
no generation. Monster targets and gameplay must therefore be retired before a
roster replacement, rather than relying on stale-token detection across it.

Original `0x433C50` reads the control singleton's current actor, active flag,
position, height (`0x443F80`) and collision position. The live view borrows
`PlayerRoster`, `ActorController` and actual actor resources for those values.
Original `0x433EA0` checks controller `+0x2dc` before interaction; the existing
`MonsterChapterInteraction` reads that actual controller image. Classifier
reports ownership review required for all three game-side addresses.

Tests use both roster identities and explicitly supplied controlled identities,
cover missing/duplicate/stale identities, controller mismatch, changes in
controlled player and manager aliasing before and after gameplay binding.
Original M01 tests exercise both the live roster domain and controlled external
identity values with real game resources and controlled gameplay services. No
ChapterHost composition is claimed here. Portable actor bounds
still have the documented SDK numeric discrepancy; original held-frame parity,
real controller frame producer and complete nonempty scene services remain
open. Identity lifetime and teardown must be coordinated by the ChapterHost.
