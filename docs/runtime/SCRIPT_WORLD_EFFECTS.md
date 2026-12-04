# Script-created player effects

2026-11-10: service139 now routes through the existing shared
ScriptEffectCallbacks::CreateOnPlayer. The portable adapter borrows the actual
scene EffectPlayback and looks up the real PlayerRoster identity and position.
Invalid indexed players return no object before any document lookup, as the
shared callback specifies. No original Windows DLL or retained native pointer is
required.

EffectPlayback::CreateAt runs the existing shared630990 creation chain with the
requested position. The position is set before preparation/task waiting and
registration; it is not patched after a default-position creation. The callback
snapshots actor coordinates and clears only its temporary handle via shared
EffectHandle::ResetThunk. Group playback retains actual ownership/completion.
It does not attach the effect to subsequent actor movement. Other script effect
entrypoints (coordinate/current-player/NPC) remain outside this service139 route.

Original5D5B10 and630990 live bodies were inspected; complete84/1142-byte ranges
match the canonical original PAL4.exe. Ownership classification remains
OWNERSHIP_REVIEW_REQUIRED; the existing game implementations are reused.

Linux/Android x86_64 original H_078 service139 tests pass: an invalid actor causes
no resource load, the valid actor creates a waiting effect at14,24,34, moving the
actor leaves the effect there, and its temporary-handle reset preserves playback.
It naturally retires after58 group updates and returns to cache; teardown leaves
zero instances. Document/playback/result receipts are byte-identical.
The original shared callback tests and existing playback/cache/FLASH regression
also pass. Three initial Switch/ARM64 production syntax checks plus the document
reader follow-up pass.

Actual chapter resource HW_TH03.1 uses a dot in its basename. The earlier mobile
document validator incorrectly rejected it. The reader now preserves that name
and loads script\\HW_TH03.1.eft directly from original CPK. Empty names,
path separators, unsupported characters and dot-dot remain rejected. Its full
parsed document report matches between Linux/Android; no asset was substituted.

Acceptance boundary: the whole-maze run with the initial service adapter still
stopped at func2002 instruction1456 on the dotted-name validator on both Linux
and Android, with matching4432-frame composition/movement/dialogue receipts. After that fix,
direct execution of the same service139/HW_TH03.1 call on Linux and Android exits1
with `portable effect object factory is not bound: EffectObject`. This is an
observed unsupported dependency, not a passing chapter-effect test or a new
mainline node. HW_TH03.1 has two referenced objects/four tasks, including nested
EffectObject, PlayEffectTask, StopEffectTask and MessageTask(ATK). Reuse PC shared
configuration/playback/task implementations and real message consumers next.
Nested H_TH03 and original target bindings must also be inspected. Do not skip
the effect/message or report fake completion to pass the script.

Evidence: H:/PAL4/artifacts/switch-script-effect-player-20261110/.
No APK/NRO or Switch-device acceptance was produced. Combat request, actual
battle operations/results/return and normal first-chapter route remain incomplete.

Recursive child inspection and RotateTask follow-up: [EFFECT_ROTATE.md](EFFECT_ROTATE.md).
The inner H_TH03 runs independently; the outer HW_TH03.1 boundary remains open.
