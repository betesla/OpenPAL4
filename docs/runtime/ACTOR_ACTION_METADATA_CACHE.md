# Original Actor Action Metadata Cache

`ReadActorMember` is the shared original `palactor.cpk` reader for player and
NPC action messages. `ActorPlayback` keeps parsed messages while an action is
active, then releases inactive records. Re-selecting a moving player's `C02`
and `C03` therefore caused the same small AMF members to be found, read, and
parsed again.

`ChapterHost` now memoizes successful `.amf` member bytes in an LRU capped at
512 KiB and 256 entries. The cache key is the exact package member name. Other
extensions, including AMD sidecars, bypass it. Missing members are never
cached, and an oversized AMF is still returned to its caller without being
retained. The package reader and memo are both retired by `StopGame`; counters
are written to the host trace immediately before they are cleared.

The cache returns a byte-for-byte copy, preserving the existing reader contract
and parser input. The host contract compares `ActorPlayback` reports for
repeated `C02`/`C03` selections using the memoized reader and a direct CPK
reader, checks the actual C02/C03 source bytes, exercises the entry/byte bounds
and missing-member behavior, and confirms that `StopGame` forces a reread after
reopen. It runs only with the user's original game data. No Switch or Android
loading-time improvement is claimed until measured on those targets.
