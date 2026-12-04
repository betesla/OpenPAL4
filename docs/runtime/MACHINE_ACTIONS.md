# Machine action tasks and real playback

2026-11-09. `MachineActionRuntime` connects the existing shared
`ActionTaskObject` to the creating Machine's actual `ActorPlayback`, typed task
views and ObjectMemory. It contains no renderer API, clock advancement, task
scheduler, completion timer or UI. The creating owner supplies the real sound
callback and must destroy tasks before retiring the adapter/playback/storage.

The shared implementation still selects/compares actions, clears pause/restart,
waits for completion, decrements repeats, restarts or holds the exact final
animation time. The adapter forwards to existing playback methods. Missing
selection retains the actual current clip, allowing the shared name-mismatch
completion path; it does not create a fake clip or substitute a duration.
Three-word action records store actual owned text in ObjectMemory. No VC6 CRT
allocator/string algorithm is reconstructed. ASCII identifiers are the supported
domain; unsupported non-ASCII or over-budget identifiers reject explicitly.

## Verification

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/machine-config-20261109/`.

`machine_action_contract.cpp` reads original Q01/Q01 and M01/1 GOB/CPKs, verifies
their first task is action3 OM07/repeat1 and loads the three actual chest models,
clips and message sidecars. The same actual playback publishes into its owning
Machine animation image; shared tasks operate on real mapped typed task images.
The six scenarios per chest cover repeat1, repeat0, repeat2, absent action,
case-insensitive task comparison and ownerless Enter/Update. The ownerless case
clears owner after valid initialization: original Initialize itself requires an
owner and is not claimed null-safe.

Linux and Android each pass 18 cases/4,320 frames. Full per-frame CPU poses,
raw clock bits, completion, remaining count and actual published animation flags
are byte-identical (`action-linux-final.jsonl`, `action-android-final.jsonl`).
Ordinary cases must actually change pose, finish and hold time==duration with
pause1; missing selection finishes on the first update; ownerless tasks do not
complete. Task destruction, unmapping and animation unbinding leave no owned
allocations. Sound path is the original `gamedata\PALSound\WC003.wav`.

The Win32 shared action contract, including factories/followup, passes. This is
a shared-source regression, not an independent original-runtime oracle. Six IDA
bodies (593260/2D0/320/380/560/950) match canonical PAL4.exe bytes; reviewed
Enter/Update/Initialize confirm the adapter mapping and task ordering. Original
literal 8B9500 is `WC003.wav`. Ownership manifests/completion counts are unchanged.
Four production source commands pass Switch syntax and NDK ARM64 syntax. The
public header also compiles without native renderer include paths.

## Remaining acceptance

The next composition now has a creating task owner for actions/rewards with
shared builder, trigger and inventory checks; see
[MACHINE_TASK_OWNER.md](MACHINE_TASK_OWNER.md). Its component acceptance does
not yet enable SceneObjects interaction or close the following production gates.

This is CPU action/playback integration with original resources. It does not yet
connect SceneObjects::Interact/Advance to the full Machine creating owner,
shared trigger/builder, actual reward hint/audio composition and task factory.
Reverse/followup ownership must retain the original separate virtual slot rather
than run automatically on normal Finish. It is not a librw GPU frame or live
original-EXE chest interaction comparison, and does not close the historical
117-pixel gate or full first chapter. No UI migration, Apple execution or NRO
build occurred. Existing reference gameplay processes were not advanced.
