# Machine initialization before first visibility

2026-11-09. The default chapter now prepares MachineServices before constructing
SceneObjects. Each Machine binds its actual task owner after playback and root
pose preparation, then dispatches initial visibility through the existing shared
GobMachine implementation. The previous post-construction chapter binder is
replaced by CreateChapterSceneObjects; ordinary late BindMachines remains for
explicit diagnostic consumers and does not replay initial visibility.

## Original evidence and reuse

Current IDA 59A5C0 ends record loading with config finalization (virtual+116),
position, rotation, then visibility (virtual+156). Machine's 5A2850 writes the
base visible flag, clears both task containers, resets +278/+27C, and invokes
normal virtual+50 when +284 and visible are nonzero. The existing PC native
scene composition already creates its Machine runtime before this dispatch;
see native/renderware/machine_initial_visibility_native.md.

Both reviewed bodies match the canonical PAL4.exe bytes. No private RenderWare,
CRT or task algorithm is added. SceneObjects reuses SceneMachine::SetVisible,
GobMachine::ApplyVisibleFlagAndRepeatTrigger and the existing trigger/task owner.
Construction-time bindings are renderer-neutral inventory/presentation/event
services; platform APIs remain in the resource factory.

Initial visible auto-touch without services now fails explicitly instead of
silently missing the original trigger. Hidden auto-touch remains untriggered and
may be bound before a later show. Uses=0 goes through the normal trigger gate and
starts nothing. No task frame is advanced during construction. All records are
prepared before the existing world-registration pass. On failure, the actual
typed task owners and animation borrowers are retired by RAII; no task is replayed
and already-dispatched event effects are not rolled back.

## Verification

Evidence root:
H:/PAL4/artifacts/librw-original-targets-20261107/clump-line-query-20261109/machine-initial-20261109/.

- Linux and Android emulator diagnostic helpers run the actual
  CreateChapterSceneObjects/StopGame entry points on original Q01/M01 CPK assets.
  Fourteen world/case reports match byte-for-byte. The existing three chests still
  complete with seven rewards, seven hints and ten WAV commands. Four live-task
  StopGame/destructor cases remain covered.
- Eight controlled initial-visibility cases vary only flags/config in memory:
  visible auto-touch, hidden then shown, exhausted uses, and a later model failure
  after earlier Machines have started. Unbound visible auto-touch rejects.
  Exhausted-count mutation updates the original attribute at its actual node;
  an earlier fixture added a competing parent attribute and failed, retained in
  linux-initial.jsonl. This was a fixture error, not an accepted production fix.
- The six-case/2,100-record existing scene trace is unchanged byte-for-byte.
  Existing scene-object resource/visibility tests and shared Win32 Machine control
  tests pass. Six actual producer sources each pass Switch and NDK ARM64 syntax.
- chapter_runtime_checkpoint --machine-initial uses the full original Q01 and
  H077 in librw, with the otherwise omitted auto-touch attribute explicitly set
  to 1 in a controlled in-memory fixture. It starts the chest before the first
  frame and later reaches an equipment reward waiting on the real hint owner.
  Three Engine replacements and three failed-restore/retry checks preserve CPU,
  resources/caches and all three 800x600 RGBA frames exactly. Restore rereads no
  package members. Frames also match the previous manual-trigger diagnostic.
  Each pair includes a 1600x624 side-by-side PNG and unscaled absolute RGB
  difference PNG (zero changed pixels, no masks or tolerance/alignment changes).

All tests were silent/offscreen and did not advance held original or emulator
gameplay. No application ELF/NRO/APK was built. The first GPU fixture rejected a
missing optional auto-touch attribute before creating a device; that failed
directory is retained separately from gpu-initial-final.

These controlled cases are not acceptance of every original auto-touch scene,
the full ChapterHost GPU loop, or original-EXE whole-frame equivalence. Task
factories other than 3/7/8/9, general reset/snapshot, reverse/followup, LocalFloat
and Obstacle owners, global event persistence, historical 117-pixel gate and
first-chapter completion remain open. Apple hardware validation remains deferred.
