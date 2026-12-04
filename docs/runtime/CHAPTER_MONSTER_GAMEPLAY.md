# Active chapter monster gameplay composition

`ChapterMonsterGameplay` borrows the active ChapterHost arena, actual Combat
host, graphics, collision cache, script stack and arena skill manager. It owns
the original-MST actor construction, shared manager identities, player view,
scene gameplay, collision/script callbacks and activity lifecycle. Grid IDs
belong to the process rather than each arena.

Encounter requests and collision scratch requests use separate
ChapterCombatHandoff documents. The collision traversal can hold a scratch
document while dispatching an actual encounter; sharing one document is not
valid. The script service borrows the encounter owner only during this arena's
lifetime. StopGame and replacement loads close gameplay before graphics,
collision or resource retirement. Early movement removal retains graphics
until fade completion or teardown, which still unregisters the clump.

MonsterSceneScripts::ModulePath is the shared module-cache alias. The alias is
not an asset extension; collision script mode comes explicitly from the host
which loads original CPK CSB, rather than an `.ends_with(".csb")` test on aliases.

Original M01 uses arena type 2. The original branch at 0x5197CC skips leader-0
conversion for type 2 but still enters players. ChapterHost now uses its
existing shared player selection/transition and actual free-movement owner.
This is not a new movement algorithm.

The isolated 800x600 offscreen M01 diagnostic uses original CPK resources and
the production loader/frames. It supplies a controlled Combat host and a
diagnostic load request, so successful loading of eight actors and first
dialogue does not prove a normal-route cave entry, actual battle or Switch
acceptance. Evidence is under
`H:/PAL4/artifacts/switch-maze-gameplay-20261110/`.

Continuation reached original func2001 instruction 892 / service181 at
story10400. This is giShowSignpost, which restores the arena manager's second
array through shared ScriptArenaSkillState and ArenaSkillManager::UpdatePlayerData
(original 0x5D7710 -> 0x522190). It does not create a signpost or open a UI page.
ChapterHost now routes it to the existing real ArenaSkillState; the shared
algorithm returns immediately when that owner's actual array is empty.
Populated actor/effect operations still require their real scene services and
fail explicitly when unavailable. No replacement empty collection is created.

The application still needs to bind the actual registered Combat state host
and its resource/UI/frame/update services. The populated loader rejects a
missing provider. A controlled diagnostic callback must not be installed in
the shipping application or treated as a completed battle.

Latest Linux `m01-final-walk` receipt: exit0, story10400, tutorial17 naturally
completed after its close input, original player unlock and scene-ready path,
180 ordinary-input frames / 120 position-changing frames, 2189 actual draws.
The diagnostic now uses original Q01.csb func1006 as its raw caller, because
the production original-step scheduler must not resume a compiled fixture
after the M01 initializer returns. Its root remains finished at depth1, matching
ChapterHost's normal stack policy; free-control admission checks actual script
completion and arena readiness instead of incorrectly requiring an empty stack.
Earlier fixture failures are retained and not reclassified as passed runs.

Android emulator127.0.0.1:5573 has executed the same corrected raw-CSB fixture
offscreen at800x600 and exited0. All180 walking records and12 dialogue records
are byte-identical to Linux, including the2189 draw count and actual120 moving
frames. Production host guards and the script hide/restore regression passed;
the four changed production source units also pass AndroidARM64 and Switch
syntax checks. No game APK/NRO was built. Source snapshots, original byte
evidence, provider reports and the comparison are retained in final-audit.json.

The optional DrawChapterSceneModels readback callback borrows RenderDevice
after scene/effect passes and before EndFrame. Capturing after that function
returns is invalid because it already ends/presents the frame. The diagnostic
uses this callback for a scene-only screenshot; it does not claim UI display
or whole-frame original-PC visual equivalence.
