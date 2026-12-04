# Combat Prepare Playback Services

`CombatPreparePlaybackServices` implements the active effect/text/RNG portion
of `ActorManagerCombatPrepare` using an explicitly supplied `EffectPlayback`
and `GameplayCrtRandom` owner. It maps the shared original literal IDs to the
Combat effect resources `CA9`, `CA10`, `CA11`, `CA1`, `CA2`, `CA3`, `CA4`, and
`CA5`; custom setting names must resolve through
`ICombatPrepareSettings::ResolveEffectName`. It creates at the original
`{0,1,1}` position, uses one repeat, checks the returned active handle, and
uses `GameplayCrtRandom`'s game site for the shared `rand()%3` selection.
Unknown names, missing assets, unavailable settings and unsupported parameters
fail explicitly.

This adapter does not create or select an effect group. The supplied
`EffectPlayback` must be dedicated to this Combat manager and must be advanced
from the actual Combat timed-effect update phase. The native prepare consumer
publishes completion through the manager's retained effect handle before
dispatching generic `effect_end`; the current `EffectPlayback` API has no such
Combat completion callback. The application must bind that callback to
`CombatPrepareEventOwner::EffectEnded`. `ChapterCombatPrepareSettings` now
exposes the live camera and ground-camera text through
`ChapterCombatScripts::Configuration()` while
`ChapterCombatConfigurationBinding` is bound. The verified native layout is:
text records begin at CombatSystem `+468` and `+484`, with the marker byte at
each record start; their read-only string views are pointer/length at `+472/+476`
and `+488/+492`. The adapter returns scoped logical name tokens for nonempty
pointer reads, actual character counts for the length reads, and resolves names
from the current `ICombatConfigurationState`. It does not treat the marker as
the length/presence gate. These offsets match the `NativeCombatSystemTail`
record publication and snapshot implementation documented in
[`native_combat_system_tail.md`](../../game/ports/windows_rw/package/native_combat_system_tail.md).
`CombatSystemFrameState` still does not own these settings.

No normal-route/ChapterHost composition currently supplies the dedicated Combat
effect group or its update/completion dispatch. The new settings adapter can
read the live script configuration, but its presence alone does not make active
`combat_prepare` or full Combat Start runnable.
