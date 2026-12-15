# Combat debug report

`ChapterCombatFactory::WriteDebugReport` is a game-thread, idle-boundary
observation of the factory's live combat roster and actual world renderables.
It includes the existing input, target, actor and task observation, current
playback state, and native resource root and indexed Frame state. The named
weapon hook records identify the actual body frame index when present.

The report does not advance playback, synchronize Frames or compute a new
pose. It also reads each owned weapon's root modelling and cached LTM without
synchronizing it. Cached LTMs may be stale and do not prove the next rendered
attachment transform. An unavailable world is reported explicitly. The
caller must record the game-frame boundary and ensure that the world is not
being mutated or rendered during observation. Separate original and host
samples are not atomic across processes.

`pal4_combat_debug_report_tests` covers the no-world input and task report.
The live-world report still requires a same-battle original/host capture;
this interface alone does not prove pose or weapon-orientation equivalence.
