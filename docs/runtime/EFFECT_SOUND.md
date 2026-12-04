# Sound3DObject and PlaySound3DTask in the portable chapter

EffectSound reuses the existing PC Sound3DObject, configuration, reset/control
and playback-facet bodies. The original factory is63E250, allocating0x5C bytes;
the historical63E270 header annotation was corrected against live IDA.
Its frame/parent transform uses public librw Matrix APIs. The path is owned by
std::string, not a recreated VC6 allocator. Construction counts share the original
effect-system+164 counter, and actual frame/path owners retire with the Sequence.

The shared PC INativeEffectSound interface is platform-free despite its historical
name. EffectAudio implements it using actual SoundServices samples and an optional
Sound3dServices consumer. It maps effect handles to their real sample owners;
it does not create a second playback engine. Borrowed audio services outlive the
effect objects. Detached samples remain manager-owned as on PC.

## Original flag and sample semantics

H_081's Attr_Sound3D_2D is0. Original617B00 takes the ordinary two-dimensional
AudioSample route658E90, historically named PlayMusic in the shared interface.
It is not background music and must not replace the current BGM. The nonzero
flag takes the spatial route659060. Thus the earlier description of H_081 as
a spatial WE050 request is withdrawn; the class name does not determine routing.

PlaySound3DTask now uses the original constructor, config, Start and task-slot
resolver. Attr_Task_PlaySound3D_Loop<=0 passes once1; a positive value passes0
for repetition. Stop617C30 calls the exact-handle stop operation, even though the
old interface method is named PlayExisting. The original per-object playing latch
is preserved. Two-dimensional position updates return false as in65A2D0.

SoundServices::PlayEffectSample reads the original WAV through its existing
resource reader and sends it to the same platform queue as ordinary sound effects.
It changes neither the script current-sound handle nor the music operation.
Pending queued/prepared samples remain stoppable before the platform reports
started. Reports still distinguish queued/prepared from actual playing; no
prepared/started/completed platform event is synthesized by EffectAudio.

Audio task targets are separate from visual targets. Sound objects retain their
real frame, task and playback owners, and are skipped by GPU creation/draw code
because original draw5A6010 is empty. They are not editor dummies or empty meshes.
Dialog reset uses the real sound stop facet; Sequence retirement destroys the
sound owner after borrowing tasks. Missing required audio/spatial services throw.
The current ChapterHost supplies the ordinary sample consumer; a spatial provider
is still required before a nonzero spatial flag can run in that composition.

## Executed evidence, 2026-11-10

Evidence root: `H:/PAL4/artifacts/switch-effect-audio-20261110/`.

- Six existing shared sound/task contracts plus sound, Sequence and Playback
  regressions pass. The portable contract covers once/repeat, stopping before
  platform start, real sample events, frame attachment, missing services,
  spatial command arguments and balanced teardown.
- Original H_081 reads all10 referenced objects and35 tasks directly from CPK.
  Tasks finish after123 updates at1/60, requesting exactly one WE050.wav with
  loops1. Linux and Android original-resource Sequence/result/sample reports
  are byte-identical using the same diagnostic seed/time1.
- The actual reused SDL audio consumer decodes the87006-byte mono PCM16 WAV at
 22050Hz, reports started once and completed once. mixer1/sound-report.json
  records the completed sample. SDL uses the dummy output device in this bounded
  test; it proves decoding/playback lifecycle, not audible Switch output.
  Android native contracts validate commands/ownership without a PCM consumer.
- Nine changed production sources pass Switch and Android ARM64 syntax checks.
  Five IDA function ranges match the canonical PAL4.exe, including the flag
  branch, loop inversion, stop and allocation. Static identity is not original-PC
  live numeric or whole-frame equivalence. No game APK/NRO was built.

## Actual maze progression

Linux and Android flow1 both pass the former func2002 instruction529 factory
boundary, submit the Jeffect001 visuals in a captured scene frame and request
the actual WE050 sample from the production resource reader. They execute3333
draws,17 dialogue records,34 confirmations and1324 movement records at story10400.
The five compared dialogue/movement/player/monster record files are byte-identical.
This is two more dialogue records and four more confirmations than the earlier
3150-draw failure; confirmations must not be counted as distinct dialogue records.

Both processes terminate with exit1 at func2002 instruction705 when Jeffect002
requires PositionTask. No actual battle request has occurred. The controlled
entry/Combat fixture does not prove normal NewGame admission, playable battle,
result handling or return to the maze. Scene sound ownership and actual CPK bytes
are verified; full H_081 rasterization parity or Android-device audio is not.

scene-comparison/ contains unscaled800x600 Linux/Android frames, their pair and
absolute RGB difference. Mean absolute RGB is0.403668 and maximum channel
difference101. The regular maze fixture still uses original wall-clock seed
inputs; it is not a synchronized same-seed image comparison. Some original
effect labels remain raw asset bytes in diagnostics; binary comparisons preserve
them and structural audit decoding explicitly uses Latin-1.

Next reuse PositionTask/position_task_config/position_task_motion, its actual
position/facing/control facets and PAL4 EffectRandom source. The effect random
singleton is distinct from the CRT stream; do not substitute CRT draws or omit
zero-bias consumption. Continue the same CSB/input route to a real Combat request,
then compose the actual Combat state, player operations, results and maze return.
