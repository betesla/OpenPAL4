# Rml Combat hints

`RmlCombatHints` owns two original ordinary hint layouts and four independent
Ending level-up hint layouts. Its caller supplies a factory backed by the real
Rml context and original UI resources, and the same `ChapterUiFrameManager`
used by Combat. Ordinary variants 1 and 2 map to view indices 0 and 1; Ending
slots 0 through 3 map to indices 2 through 5. The owner allocates logical tokens
in the frame manager's `ObjectMemory`, schedules and cancels named events in its
actual `TimedCallbackOwner`, and retires views and tokens on release.

Positions are normalized source coordinates. The first layout sizes its text
and frame using the same text-height +1 and maximum-line-width +7 adjustment as
the original, then both layouts center their root at the requested position.
The z-order cleanup flag distinguishes ordinary popups from level-up hints.
Closing a hint cancels its callback immediately; the original timer collection
unlinks canceled event nodes on the next positive timer advance.

`combat_hints_contract.cpp` is a candidate hidden SDL/Vulkan/Rml contract using
original UI resources. It has not yet been built or run. A caller must wire the
owner into `RmlCombatUiBindings` and `RmlCombatEndingWindowServices`, and retire
it before the frame manager; this file alone does not establish playable battle.

The SDL combat platform also routes the original action-text callbacks through
the live Stats event and task-owned database record: Magic uses the text pointer
at offset 16, Property at 20, and Stunt at 12. The shared original hint logic
selects the position and duration. Immunity events resolve their live Skill
payload's actor facet and enqueue the original `mianyi` image on that actor's
visual queue. Payload and record identities are checked during synchronous
dispatch; they are not retained after the event. These routes require a live
battle and do not by themselves verify a complete encounter or Scene return.

The protection event routes through the original default hint callback after
checking the attack owner's synchronous protection payload. It closes the
general hint, reads GameString 0x139 and displays it in CombatHint 2. The
protection payload is retired immediately after event dispatch.

Loot messages use the original GameString formats and Property catalog, with
the original positive-value sound and two-second timer. The portable view uses
CombatHint 1 for these notices; the original uses the separate general
HintWindow, so their visual equivalence is not yet established.
