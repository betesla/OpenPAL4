# Chapter graphics recovery through librw

Active canonical-player chapters now use the complete resource transaction in
SuspendChapterGraphics/ResumeChapterGraphics. The former shadow-only rejection
has been replaced by coordinated preparation of objects, NPCs, players and
optional monster graphics. Platform composition still owns the actual context
and render target; no window, GL, SDL, EGL or original Windows DLL type enters
these gameplay interfaces. UI migration remains outside this work.

## Retirement and commit

Before publishing a handoff, capture the actual chapter/monster resources and
complete Frame/shadow domain, and preflight actual producers. The handoff retains
CPU checkpoints and original owner identities. Once published, the host gate
rejects simulation, new-game entry and render preparation. Retirement detaches
actual producers, suspends UV resources, releases the scene renderer/target
callback and permits the previous Engine to die. Partial retirement is retryable.

Restoration checks the original arena/script/object/NPC/player/monster/UV owners,
then creates the platform target, prepares monster resources, reconstructs the
chapter resource domain, and rebuilds UV dictionaries without stepping their
clocks. The host remains frozen throughout. The shared scene transaction then
prepares object/NPC/player candidates, validates all plans including monsters,
restores global Frames including external monster roots, and performs nonthrowing
producer commits. Publication and wall-clock compensation happen only after all
potentially failing resource work. Game clocks, RNG, scripts, action selection,
logical scene entry and CPU resource allocations are retained.

If preparation or Frame validation fails, UV resources retire again, candidates
release, and the empty destination camera/ambient/dirty-root domain is restored.
The host remains suspended for retry. Target creation failure also preserves the
checkpoint. The target callback cannot recursively suspend/resume or advance the
host. A shared checkpoint lease and post-callback owner checks permit StopGame
inside target preparation to destroy the source safely and reject restoration.
The actual game/audio owners are retained during normal handoff; autonomous audio
playback is not restarted by rendering recovery. Hosts remain single-threaded.

The actor-only compatibility branch remains available. Its failure cleanup now
also retires already-resumed object resources. Sudden unnotified context loss and
terminal canonical-resource abandonment are separate, still-rejected boundaries;
no checkpoint is fabricated after loss.

## Prepared monsters

MonsterProducerGraphicsResume keeps actual pose/root producers frozen while
candidate consumers exist. MonsterGraphicsResume owns new native renderers and
provides their Frame inventory without publishing them. Registration, cached
render frames, actual CPU instances and distance owners remain unchanged.
Cancellation releases producer leases before candidate renderers. Destroying a
source cancels its outstanding plan; stale Validate/Commit/Renderers calls reject.
Public Commit rejects repeat publication. Existing immediate restore APIs reuse
these plans rather than duplicate reconstruction.

## UV interpolator registry correction

Repeated Android Engine creation exposed librw's empty uvanimClose callback:
Engine open registered0x1C0/0x1C1, while close retained both entries. By the sixth
Engine open the fixed ten-slot table exhausted its capacity. Android asserted;
Release builds could silently fail a subsequent registration when assertions were
removed. Earlier Frame-count/Engine-state checks did not detect this registry leak.

uvanimClose now unregisters those same two entries, following the existing HAnim
plugin open/close ownership pattern. No interpolation, math, stream or rendering
algorithm changed; capacity was not increased. A new diagnostic checks IDs1,
0x1C0 and0x1C1 are absent after every Engine retirement. The old implementation
fails that check on SDL, independently of the Android assertion. Both failed
runs and the pre-fix source/hash are retained as regression evidence.

## Verification and open gates

Evidence root:
H:/PAL4/artifacts/librw-original-targets-20261107/chapter-complete-handoff-20261110/.
Final results and exact source/binary identities belong to final-audit.json.
Native provider acceptance uses outputs labelled *-final after the registry fix.
Additional final regressions are identified by regressions.json.

The host diagnostic starts through original CSB and media tokens, performs two
successful full handoffs, injects target creation and late Frame/UV failures,
checks exact rollback and wall-clock compensation, continues the real host loop,
and destroys the CPU source from a third target callback. EGL/Android replace
native contexts. M01/M02 visual fixtures independently exercise20 real monster
instances with prepared cancellation, Frame failure, public commit/repeat rejection,
source destruction, native state, shared render queues and production staging.
These fixtures are not a populated first-chapter mainline equivalence claim.

Whole original-EXE frames, cross-provider parity, Q06 whole-frame/gameplay, the first chapter,
simultaneous populated NPC/player shadows, abrupt context loss, Switch hardware
and Apple remain open. No game APK/NRO build/install, original-reference process
input/restart/memory write, UI migration or commit is part of this change.

## Final execution (2026-11-10)

After the UV close correction, SDL, native EGL and Android emulator127.0.0.1:5573
passed the host handoff and M01/M02 native monster cases. The registry-empty gate
now passes after every monster Engine retirement, including Release builds.
Per provider the host completed two recoveries plus one callback source-destruction
cycle; the monster fixture covered20 original instances and production staging.
Ten further cases passed: CPU object/public headers, scene/player lower-level
recovery, CPU-only monsters, three resource/Action/Machine variants, focused UV
samples and eight real original-CPK sky animation samples with exact rewind.

112/112 mandatory RGBA image pairs passed, each with unscaled side-by-side and
absolute RGB diff PNGs. Additional cross-provider host/monster comparisons remain
0/8 exact and are retained FAIL. These are lifecycle/continuation image gates;
none is a new original-EXE whole-frame acceptance claim. Host UV captured-state
equality and rollback were checked; populated later-scene UV float-word coverage
and simultaneous NPC/player shadows are not established by this first-scene run.

Android ARM64 syntax passed for five production sources, the library UV source
and two diagnostics. Actual Switch devkit syntax passed for the same six
production/library sources. Android binaries and M02.cpk are read-back SHA256
verified. Early diagnostic callback failure, Android registry assertion and SDL
registry-red failure are retained, separately from final post-fix acceptance.
No game APK/NRO or commit was produced.


Q06 palette follow-up (2026-11-10): the original-shadow abort is resolved;
see [Q06_SKIN_WEIGHT_COUNT.md](Q06_SKIN_WEIGHT_COUNT.md). Historical and
cross-provider visual differences remain failed gates, separately from recovery.
