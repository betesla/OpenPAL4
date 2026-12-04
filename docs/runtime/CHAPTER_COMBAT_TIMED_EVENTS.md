# Chapter Combat timed events

`TimedCallbackOwner` owns an independent 24-byte collection and publishes it
through a caller-supplied `ObjectMemory` slot. `ChapterCombatTimedEvents` uses
it to publish System +412 in the same memory as the System. A UIFrameManager
can use another owner at its own +416 slot, and must advance it from its own
UI clock. The two owners never share a collection. Each owns event and repeating-timer
nodes, names and executable callback objects. The shared
`TimedCallbackCollection` performs update, name cancellation and release;
`ReleaseCallbacks` releases owned callbacks in event-then-timer order while
retaining the original nodes and counts until a nonzero update removes them.

An update invokes an event only when remaining time is strictly less than the
delta. Repeating timers run at most once per update and preserve the shared
overrun rule. A callback may schedule or cancel events during dispatch; nested
updates, global release and close are rejected. If a callback throws, the
exception propagates and the current node remains available for retry or
cancellation. Callers must retire this owner before the System it borrows.

The standalone test covers nonempty event and timer lists, boundary timing,
callback ownership, release and delayed node cleanup, exceptions, self-cancel,
member publication/retirement, and isolation between two owners with separate
updates and cancellation. It does not establish the full Start path or
the original callback consumers.
