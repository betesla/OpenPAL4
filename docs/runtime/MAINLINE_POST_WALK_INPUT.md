# Bounded ordinary-input plans after house entry

The private `pal4_chapter_mainline_probe` accepts
`--existing-ui --walk --post-walk-plan FILE`. It first runs the existing
new-game/64-idle/180-walk diagnostic, then applies the plan through the normal
ChapterHost direction and confirmation inputs. It does not select objects,
call scene script entries, write positions/story values or bypass collision.
The existing UI composition supplies the real owner bindings; no UI
implementation is migrated or changed by this diagnostic.

Each non-comment line is `frames x y confirm`. Frames must be 1..10000,
directions finite and in [-1,1], and confirm must be 0 or 1. There may be at
most 128 segments and 10000 total requested frames. Empty/unreadable plans,
extra tokens and commands are rejected. The opening retains a 6000-step budget;
the overall driver budget adds the bounded plan length (at most 16000 steps).
If the post-walk phase has not started by step 6000, the driver explicitly stops
with opening_step_budget_reached. Reports expose step_budget. Earlier captures
used a single 6000-step cap; their completed traces remain valid. Duration and press/release edges plus
invalid-command/bounds rejection are covered by `pal4_mainline_input_plan_tests`.

In this optional phase logical dialogue confirmation continues every 15 steps,
and normal media tokens are retired without playback. This is explicitly a
single-page logical mainline diagnostic, not movie/audio/UI acceptance.
`post_walk_input_plan_completed` means only that the requested input elapsed;
it must never be interpreted as successful object interaction or chapter
completion. Inspect the original CSB execution and resulting scene/story.

`post-walk-frames.jsonl` records the actual post-update player state. New
captures additionally record the pre-update requested direction/confirm,
post-update scene, and the current SceneInteraction owner report (candidate
handles and NPC/GOB/event request counters). Scene handoff replaces that owner,
so counters are per scene owner, not global totals. The original preceding
`walk-frames.jsonl` input_y field remains post-update state, as documented in
[MAINLINE_DIRECTION_INPUT.md](MAINLINE_DIRECTION_INPUT.md).

## Recorded attempts (2026-11-10)

Evidence root:
`H:/PAL4/artifacts/librw-original-targets-20261107/post-walk-interaction-20261110`.
All runs use 800x600 offscreen SDL and llvmpipe, preserving the previous
D3D12 image baselines and their unresolved differences.

- `sdl-route1` reaches the bed obstacle and stops near (-73.1001,6.3912,-20.0720).
  Confirmation does not start func2002.
- `sdl-route2` goes around it but stops near (135.0347,6.3089,29.9594),
  approximately 61.84 horizontal units from MO003. Its original interaction
  radius is 60; no func2002 execution is observed.
- `sdl-route3` stops near (121.011635,6.42592049,30.1041527), still outside
  both bow objects' interaction radii. Again no func2002 execution is observed.

These failed routes are retained as evidence. No object radius, visibility,
eligibility, collision result or game algorithm was changed to make them pass.
The original GOB record positions and radius identify potential input routes;
they do not prove movement equivalence or successful selection.

`reach-bow-north.txt` / `sdl-route4` goes inward before approaching the bow.
At post-walk frame 160 the only requested confirmation selects handle
0x30001000 (MO002); the real GOB script dispatch pushes func2002 once. The
original script executes dialogues 40026..40028, hides both bow objects,
adds properties 3103 and 3241 (one each in the actual inventory report), and
returns to Q01 at story 10300. That 1162-frame plan ends during fade-in;
it is not a completed-script checkpoint.

`reach-bow-complete.txt` / `sdl-route4-final` extends only the final released
idle segment by 180 frames. All 1162 common parsed frame records are exactly
equal, including requested input, player float words, scene and interaction
reports. Walk trace, inventory, dialogue input log and final navigation also
match exactly. At overall step 5988 / 5963 draws, func2002 is finished without
an error, the controller is enabled, and Q01 has retained 106 unlocked frames.
See `routes-audit.json` and `replay-comparison.json`. This is normal-input
bow collection and return-to-field integration evidence, not original-PC
equivalence or completion of the cave/battle route.

The SDL diagnostic and Android x86_64 native helper build; the driver and plan
parser pass Android ARM64 syntax checks. ADB initially had no device; later
the x86_64 emulator became available as 127.0.0.1:5573. The same native helper
then completed the full plan using an 800x600 EGL pbuffer (no foreground app),
with renderer `Android Emulator OpenGL ES Translator (Google SwiftShader)`.

`android-final` and `cross-platform-comparison.json` record the actual result:
all 180 walk records, 1342 post-walk records, 28 dialogue input records, final
player navigation, controller and inventory reports match SDL exactly. Every
endpoint field also matches except the explicitly reported renderer identity.
This includes step 5988, 5963 draws, completed func2002, enabled control and
106 unlocked Q01 frames. The full Android run is distinct from ARM64 syntax
validation; neither establishes Android ARM64 hardware acceptance.

No APK/NRO or game executable package is generated.
Original-PC same-input/whole-frame parity, Switch hardware, the remaining
cave/battle and first-chapter endpoint remain open.
