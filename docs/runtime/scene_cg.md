# Scene CG boundary

`SceneCg` owns the portable OldTV effect lifetime. Script index 11 selects
dispatcher key 12; other indices return an unsupported diagnostic. The resource
callback must read the requested full path from the user's game data. The backend
receives the original FX bytes and configuration 0x105. Its capture and draw
operations run after the world and before UI, so UI colors are unaffected.
The backend draw owns restoration of its graphics state. The portable pass
scope checks EndPass before End and does not duplicate GPU state restoration.

Call `Close` while the graphics context is valid, or `Abandon` after context
loss. Stop releases the loaded effect, and replay reads the resource again. The standalone
contract test accepts an optional path to the original OldTV.fx to verify its
bytes reach the backend; it does not establish GPU or visual equivalence.

## Chapter composition and verified scope (2026-11-12)

`IChapterCg` is owned by the current `ChapterHost`; services 136/137 route to
that owner. The librw adapter reads the original FX from the user's `2d.cpk`
into memory, validates the supported original profile and captures the current
world framebuffer before drawing OldTV. `render_frame.cpp` executes
this after world effects and before UI/readback, under the `scene.cg` profiler
scope. No extracted FX cache is required. The data root is obtained at playback
time because graphics binding precedes assignment of `host.game_data`.

CPU original-FX and GL original-CPK contracts passed. The latter also checks
UI composition, stop/replay and graphics suspend/resume without losing the
CPU effect selection. A late-root regression rejects the earlier constructor
capture bug. The natural SDL route subsequently passed CG activation and
stopped at unbound service274 in Q01 story10601, not at CG loading.
Original D3D9 versus GL rounding remains nonidentical; see `OLDTV_PASS.md`.
