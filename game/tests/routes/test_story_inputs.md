# M01 story checkpoint driver

Start after `TestPostCombatRoute` confirms the Q01 memory return and M01
`func2004` or its first request. Sample live owners each frame. The returned
`combat` selects a fresh `TestCombatInputs` with the corresponding
`m01_first_scripted` or `m01_second_scripted` policy. Forward real EndSequence
events to that instance; report its done/success only for that encounter. Its
success requires the applied request, result 2 and M01 Scene return. Do not
reuse a completed instance for the other encounter.
Set `combat_driver_kind` from the policy owned by that exact driver instance.
The coordinator ignores completion from the previous encounter while the
next real request is being attached to a fresh driver.

`key` is an original DirectInput scan code: send both normal down and up via
the existing input path. The caller must map it to the platform event correctly;
Water is scan code 3 (SDL 2), Enter 28 and Escape 1. Tutorial and dialog flags
must represent the active input owner. Magic visibility, selected Water and
first row identity must come from the live UI, not an assumed sequence. The
5000 flag must come from the live party Player collection and service 161 flag
from an actual successful `giCheckMagicMastered` observation after learning.
After observing 5000, Escape repeats while the real page remains visible; the
script's service 161 query runs after returning to Scene. Missing evidence waits until
the bounded timeout; it never implies mastery or a successful battle.

`TestChapterDepartureInputs` can also start independently from a real M01/1
`11100` save; its first observation must match that state and have no assigned
combat. Its success covers only this departure segment, not the preceding
NewGame, battles or teaching. `TestChapterStoryInputs` delegates to this same
driver only after its own two battle returns and lesson evidence.

After the M01 `11100` checkpoint, `route` requests a separate ordinary-input
waypoint navigator: `m01_tomb` reaches the M01/2 trigger, `m01_exit` reaches
Q01, `q01_house` reaches Q01/N02, and `q01_tree` goes from N02 through Q01 to
N03. These are navigation intents, not commands to load a scene. Supply routes
for each observed world/area and story value. The candidates in
`test_chapter_story_waypoints/` pass offline ground-corridor checks but still
need real wall, character-clearance and normal-input verification. Suspend and
release movement whenever `route` becomes `none`.
Route selection requires live Scene control enabled and script idle, with no
dialog or tutorial; a route endpoint alone is never progression evidence.

Supply actual loaded area names and story owner values every frame. Record the
actual `giShowPoetry(1)` operation, the `Pal4B.bik` start and its matching
completion, explicit skip, or failure from the media owners. Keep these event
observations until sampled. The driver requires, in order, M01/2 at 11100,
11400, Q01/N02 at 11400 and 11500, Q01/N03 at 11500, departure poetry 1,
Pal4B start and outcome, 20200, and M02/1 at 20200. A completion and an
explicit skip are separately reported in `movie_outcome` and `boundary`; skip
does not prove playback. A failed movie fails the test. M02 alone cannot pass,
because Q01 `func1007` can also load that map. No automatic movie skip is sent.

The coordinator emits no movement itself: the caller must connect and validate
each route against real observed position/yaw and normal key events. Random
combat during this post-11100 segment is handed to a fresh `TestCombatInputs`
with `random_victory` only for an applied monster 0, turn 0, result 1 request.
For each `combat == random`, create one driver per returned nonzero
`combat_generation`, forward real EndSequence and key-handling events, and
report that driver's kind and generation alongside its done/success result.
An observed EndSequence(0) for that same generation must set
`random_end_sequence_zero`. A failed driver, result 0, or return to a different
world/area fails; movement resumes only after actual Scene return and the
matching driver's success. Old completion receipts cannot close a later fight.
The current random-victory driver itself requires an M01 Scene return; other
worlds need a compatible driver before they can pass. No state, position, damage, randomness or script
is changed. Runtime integration and a natural-input end-to-end run remain
required; passing the isolated logic test does not establish departure.

Linux diagnostics opt in with `--test-combat-inputs --test-post-combat-waypoints
PATH --test-chapter-story`. Without the last option the existing post-combat
checkpoint still ends the run. The opt-in writes `chapter-story-inputs.jsonl`
and continues beyond M01/11100 toward the ordered departure evidence, or a
failure boundary. The offscreen Scene remains 800x600. Passing a diagnostic
logic contract does not establish that chapter one is complete.

Windows Vulkan can also begin from a genuine M01/1 story 10600 save. Use
`--hidden --load-slot 0 --route PLAN --route-waypoints POINTS
--test-combat-inputs --test-combat-policy m01-first --test-chapter-story`.
The route must trigger the original memory scene and the actual 2579 request.
The imported route keeps its first battle driver when the chapter coordinator
takes over. It then requires both original result-2 returns, the real 5000
learning and service 161 query, and the idle, controllable M01/1 story 11100
checkpoint. The resulting boundary is `battles_lesson_completed`. Supply
`--test-departure-waypoints DIRECTORY` to continue onward. A replay that uses
`--test-position` records its separate test placement receipt before normal
movement crosses the event.

Windows VK also accepts `--test-title-new-game` in place of the imported
save. Combine it with `--test-quiz-input` and an empty private save root to
earn the original quiz rewards before selecting New Game. In the walk to the
memory event, random encounters use their own normal-input victory driver.
The waypoint sequence resumes after the same encounter returns to the field.
Once the original 2579 request is observed, scripted combat takes ownership.
The second fight reads the real dragon grass stock, including rewards earned
through the Q01 script. Counts from diagnostic fixtures are recorded separately.

The uninterrupted pre-fix run `vk-m01-natural-024901` won four ordinary
encounters and reached the real memory event. It then reproduced a first
scripted-battle startup failure unique to the continuous route. The shared
combat platform had cached only the original solo party, so it had no stat
receiver for the newly joined player. Give each slot its own receiver when
the platform is created, then resolve the actor's original model from the
live roster when the slot joins. If actor creation throws, retire the partial
roster before releasing the loaded combat world.

The fixed `vk-m01-party-025732` replay starts at the title with an empty save
root and reaches M01/1 story 11100 with player control restored. Five ordinary
encounters return with result 1. The scripted 2579 and 2602 encounters end at
turn 4 and turn 7, both with result 2. Both protagonists learn 5000 through
the in-game Magic UI. The second fight consumes four of the five dragon grass
earned from the title quiz; one remains on the field. The battle inputs do
not fix the random seed, restore HP, set enemy HP or place the player. The
opening movies are explicitly skipped for this replay and story-only time
acceleration leaves battle and navigation at their normal rate.

The separate imported-save run `vk-m01-exit-030619` starts at M01/1 story
11100, wins two further encounters, enters M01/2, completes the tomb poetry
and reaches M01/3. The 240-second replay budget expires while the exit
dialogue is active. It verifies the additional battles and tomb transition,
while the complete departure remains open.

The extended imported-save run `vk-m01-exit-long-031115` adds five
successful ordinary encounters and reaches Q01/Q01 at story 11400 through
the actual cave exit. The old `q01_house` diagnostic path stalls beside a
wall at approximately X=-2218, Z=-789. A conservative path reverses the
established cave approach, then enters the original house trigger.

`vk-gallery-and-departure-032708/departure` verifies that updated route. It
returns to N02, continues through the treehouse and reaches M02/1 at 20200.
The explicit skip was dispatched before the movie reached its first
decoded frame, so the strict playback assertion did not pass. During the
subsequent dwell an original one-shot music completion exposed the missing
scene-music restore callback. The callback now queues the original restored
track with its three-second fade; the runtime music contract verifies this
alongside filtering of old finish events.

`--test-departure-dwell SECONDS` keeps a successful hidden departure
running in Taiping Village (M02/1, story 20200) and rechecks restored control
and runtime health at the end. In `vk-music-stability-033927/tail` the
original Pal4B reached decoder EOF and the 70-second dwell passed. This tail
capture starts at N02/11500 and does not inherit the same one-shot music
state as the whole cave-departure run. The runtime playback-queue contract
independently verifies the restore operation.

The later full replay `vk-exit-music-full-034340` reproduced a separate
crash in a two-member M01/3 encounter. The original protection action
delivers an attack-owned payload. The statistics subscriber now resolves
that payload through its actual owner. Flee failure likewise uses the
actor-event owner. The original combat-stats contract exercises both
events with the actor roster and stage bound.

Normal victory teardown now releases the battle actor dispatch bindings
before closing combat statistics, including when the battle retires through
the borrower callback. The follow-up Windows VK run
`vk-scene-and-retire-043017/departure` loaded the original M01/1 story 11100
save and won five ordinary encounters. It continued through the tomb, cabin
and treehouse, played the original departure movie to decoder EOF, then
remained playable in M02/1 at story 20200 for the 85-second arrival dwell.
The mixer retired the one-shot `p23.mp3` and started the restored `p03.mp3`.
This run used a dummy audio output and verified mixer events. Battle and
movement ran at normal speed. The earlier new-game run reached story 11100
separately.

The uninterrupted run `vk-newgame-to-taiping-044134` used an empty save
directory, played the opening films and reached the actual second scripted
encounter (2602) after five ordinary victories and the 2579 result-2 return.
It exposed an animation subscription conflict at battle frame 1292. Han
Lingsha confirmed dragon grass while Yun Tianhe still had wounded animation
`Z04` active. This receipt records a failure in the second battle, before
Magic training or departure.

Both message-driven battle actions may observe animation messages for the
same actor in the original. Portable playback now keeps separate battle
subscriptions by owner. Each task receives the shared actor-filtered
message once and unsubscribes independently. The playback test covers
multiple simultaneous subscribers and subsequent dispatch after one retires.

The Windows VK build and the playback, original property-chain and
combat-statistics contracts passed after this change. The full
`vk-newgame-to-taiping-fixed-050901` replay uses the failing run's battle
seed for reproduction while retaining normal movement, HP, items and
battle commands. It completed encounter 2602 with result 2 after four
item-3004 uses. At frame 1012 the first confirmation overlapped the
other party member's wounded animation `Z04`. The battle returned to
Scene and the four consumed items were written back. A default-seed
full playthrough remains a separate check.
The seeded run continued through the Magic lesson and regained control in
M01/1 at 11100. This run stopped at
`departure_waypoint_budget_reached:m01_tomb`: the route copied from the
imported save begins across the cave, and ordinary motion hit a wall at
`(-29.2274, -853.904)`. The live state still reported free control. The
next continuous run needs a tomb route that starts at the actual post-lesson
position. The distinct fresh-run route in
`q01-departure-from-fresh-11100-20261201` starts at the observed
`(-135, -1095)` landing, moves away from the wall and joins the
previously walked suffix. The new prefix has been checked against
the original collision floor. The default-seed New Game replay
`vk-newgame-to-taiping-fixed-052740` reached M01/2 at 11100 using this
route after both scripted battles and the Magic lesson.

That Windows VK replay completed in a single process from the title and
an empty save root to M02/1 at story 20200. Seven ordinary encounters
returned with result 1 and the encounters 2579 and 2602 returned with
result 2. The run used the original quiz rewards and ordinary gameplay
input, with default randomness and no test position or health writes.
Movement and combat ran at normal speed. The diagnostic accelerated
locked story and movie playback, and all four films reached decoder EOF.
`departure_movie_completed` and `departure_arrival_dwell` passed and the
process exited 0. During the 85-second arrival check, the one-shot music
owner retired `p23.mp3` and the mixer started `p03.mp3`, with dummy audio
output. The executable hash and exact arguments are in the run directory.

The M01 command-wheel comparison used identical `0.dat` bytes in Inject
and VK, normal movement and each game's natural random encounter. Both
display the original action availability colors. VK initially lacked the
bottom portrait and stats: the role view was initialized after the party
join event and its initial visibility reset the slots. The delayed view now
refreshes from the live party on creation. In
`vk-m01-combat-hud-050739`, the portrait, stats and target marker were
visible in the selection frames and the battle returned normally to Scene.
The fixed capture is a selection frame, while the original baseline is the
command wheel. The camera poses and enemy counts consequently differ.

The `vk-m01-pointer-hud-060107` replay then captured the repaired HUD in
the actual command-wheel stage, before the SDL mouse click on Attack.
`combat-command-original-before-after.png` shows the original and both
VK revisions at that stage with the same save. The restored portrait and
197/60/33 values are visible. The encounter composition and animation
sample differ between engines. The latest VK mouse attack, target
confirmation, victory, and return to Scene also passed.

In `vk-help-flow-050440`, a real click on the cave HUD opens the original
Help layout, reads entry 8, saves its seen flag and returns to Scene via
two Escape presses.

The Windows VK `--test-flee-reentry` diagnostic starts with command 6 and
retries on subsequent controllable turns if the original flee roll fails.
It requires a real flee EndSequence, a Scene return, a new
encounter and a click on the new encounter's actual attack button. It fails
if the click does not enter valid target selection or confirming leaves the
same actor in the command phase.
The 2026-12-01 replay `vk-wound-flee-023700` verified this sequence at
1280×720 from the M05 regression save, including a normal mouse click and
target confirmation in the second encounter. That replay used a positioned
fixture and fixed seed to reproduce the input transition.

`vk-m01-flee-reentry-237-071123` passed the equivalent replay in M01/1 at
story 10600 from a private copy of the 237-HP save in
`m01-scripted-first-011843`. It used ordinary movement and commands with the
default combat RNG. The third flee roll succeeded, and the second encounter
accepted the actual mouse click on Attack and the target confirmation.
The replay stops once the command enters Combat execution.

`vk-m01-magic-11100-071437` loaded the original M01/1 story-11100 save and
reached a two-frog ordinary encounter by movement. The real Magic selector
reported 5006. Confirming the first target spent 15 MP (46 to 31) and played
Z07. The caster returned to idle before the next command. The selected
enemy did not lose HP in that cast, so this trace does not establish spell
damage. Normal attacks finished the encounter and returned to Scene.

The rebuilt `vk-m01-magic-11100-072956` replay from the same save recorded
5006's AMF attack event, H_XS007, an accepted hit roll, and Skill 7506. The
selected 2501 went from 30 HP to 0, the caster returned to idle, and the
fight completed. `PAL4_TRACE_COMBAT_MAGIC=1` reports these gates without
drawing from the RNG. The Inject capture in `inject-m01-magic-11100-072031`
uses the same save and normal input. The two runs have independent RNG and
camera timing. The selection panel now uses the original battle effect
summary (`PROP`) for both Magic and Stunt records.

`vk-m01-item-11100-072628` used the original 3000 healing item from that
same save. The normal selector opened with the item enabled, showed the ally
target, and played Z08 after confirmation. Tianhe's HP rose from 167 to 306
before the enemy attack landed. Inventory count went from five to four and
the fight ended with an ordinary victory and return to Scene.
The newer `vk-m01-item-11100-075004` replay also completed after changing the
Combat Property description to the original `PA_PROPERTY` text. Its capture
shows the ground selection glow beneath Tianhe during ally targeting.

`vk-m01-stunt-11100-073039` opened Tianhe's empty Stunt list from that same
save. Enter left the list open with no action, Escape returned to the same
turn, and a normal attack command resumed the fight to victory. This is an
empty-list check for that save.

`vk-stunt-paired-081435261` walked from the original M01/3 story-11400
save into a normal encounter. The optional SDL replay selected Lingsha
(record 1002) and her actual learned Stunt 5507, then confirmed enemy 1.
Frame 438 recorded the rage cost (84 to 79) and animation T01. The actor
was hit before an attached effect was observed, and no player impact for
7407 or loot transfer was logged. The battle ended in a normal victory.
This run verifies selection and cast start.

`vk-stunt-paired-083730021` used the same original save, a normal two-enemy
route and Defend on the waiting turns. On Lingsha's second turn, Stunt
5507 advanced through the original T01 commands and stole one 3000 item.
The next effect update failed in `H_TH01.1` while starting a sample.
`vk-stunt-paired-084123205` reproduced the failure with seed 400870413
and traced the original request to `gamedata\PALSound\WA06.WAV`.
The shared 2D effect and 3D sound paths now accept mixed-case WAV
extensions, while asset lookup retains the original path spelling.
`vk-stunt-paired-084858634` replayed that seed with the rebuilt Windows
VK player. It started the `WA06.wav` sample, applied Skill 7407, stole
one 3000 item, finished the T01 action and won with result 1. Scene
control and the inventory containing the stolen item were observed
after returning. The game process exited 0.

`vk-stunt-paired-085022403` used default randomness and ordinary SDL
commands. Lingsha began 5507 and was hit before its impact. Ordinary
attacks then won and the game returned to M01/3 without a runtime error.
`vk-stunt-paired-085135395` used default randomness on the same route.
Stunt 5507 dispatched Skill 7407 and finished its action, the stolen-item
count stayed unchanged, and the party won and returned to M01/3. The
input file contains movement and ordinary battle commands only. Both
default-randomness runs exited 0.
The portable 2D and 3D sound contracts also passed the uppercase WAV cases.

`vk-m01-target-pick-dwell-074406` captured the ground glow and overhead
marker during real target selection and completed the fight. The ground
effect uses the original `pick` resource attached to `hook_ef_pos` and the
Monster initial bound radius times 0.025. Deselect stops `pick` and releases
`OM03`. `PAL4_TRACE_COMBAT_TARGETS=1` reports creation and the effect
playback at frames 1 and 30. The nested strips load the original textures
and start the original RumpShahdow tasks.

Add `--test-departure-waypoints DIRECTORY` to supply the five candidate files.
`TestChapterDepartureWaypoints` selects the file by both intent and actual
world/scene, preserves progress across modal pauses, releases movement when
no route is requested, and rejects a missing route or an exhausted endpoint
that never triggers its real event. It does not load a scene or write a pose.

`--test-departure-from-save --load-slot N --save-root ROOT` instead starts the
separate `TestChapterDepartureInputs` on a genuine loaded M01/1/11100 state.
It requires the waypoint directory and is mutually exclusive with the full
story diagnostic. Its trace explicitly states that it validates only the
imported-save departure segment. It does not manufacture evidence for the
two battles or Magic lesson, nor establish a new-game-to-departure run.

Pal4B observations consume actual `Media::MovieEvents()` and match the
generation and operation ID. EOF, explicit skip and failure remain distinct.
Poetry observations come from `ChapterPoetryApplication::Observe()`, and
normal UI drawing advances the original poem, timer and script wait.


## 原档尾段诊断

`--test-departure-tail` 必须与 `--test-departure-from-save`、独立 `--load-slot` 和尾段路点一起使用；它严格要求首次观测为 Q01/N02、剧情 11500。该模式只验证从该原档起的后续段，不将 M01 或此前 Q01 过程记为本次通过。通过要求实际进入 N03，原诗文 1 完成，Pal4B 确实开始并正常结束或被真实输入跳过，剧情到 20200，最终到 M02/1。日志 scope 和 `departure_tail_movie_completed`/`departure_tail_movie_skipped` 边界与完整离山模式区分。参考夹具 `H:/PAL4/objs/runs/m01-shadow496/save-audit/original/0.dat`，运行前复制到隔离保存根，不覆盖来源档。

Windows VK 完整播放尾段时请给 `--test-seconds` 留至少 360 秒。共享播放层会在 VideoA 和 VideoB 中查找原影片，播放期间静音场景混音，结束后恢复原音量。2026-12-01 的隐藏测试从原始 Q01/N02 存档进入树屋并完成诗文，Pal4B 在 VideoB 中读取并自然播放 137.4 秒，随后进入 M02/1，剧情 20200。记录在 `G:/codex-builds/pal4/vulkan-combat-verify/departure-eof-015103/logs`。

## 采集点验收

`--test-object-interact` 从隔离存档定位到指定物件，等待相机更新后发送一次普通 Space 输入，并把原配置奖励、库存逐 ID 变化和物件的使用次数写到 `test-object-interact.json`。逐点验证时将路点设为当前站位，避免测试按键与跑图同时发生。Q01 室外 `item001` 至 `item007` 已分别验证奖励到账。现有存档中的 `item008` 和 `item101` 使用次数已耗尽，整条路线仍需从未消耗这些物件的状态开始。

在 `vk-pickup-walking-032256` 中，两个隔离空存档都从标题进入新游戏、取弓并步行到目标，未指定测试坐标。普通 Space 确认后，`item008` 发放 3035 一份，`item101` 发放 3182 三份以及 3558、3648 各一件。两次回执均验证使用次数从 1 变为 0。

`vk-music-stability-033927/treehouse` 在剧情 10300 普通步行进入 N03，等已有场景提示退场后通过 Space 获取装备 3622，使用次数从 1 变为 0。

`vk-q01-natural-pickups-20261201-052032-555` 对 `item001` 至
`item007` 各开一个独立空档，从标题开新游戏、取弓后按原地形步行。
`item001` 和 `item006` 分别通过攀爬点 2 和 1，下行脚本、落点与
恢复操控均通过核验。七项均用普通 Space 交互，使用次数从 1 变为 0。
发放物品 ID 依次为 3000、3006、3038、3037、3000、3006、3035，各一份。
七项与此前实跑通过的 `item008`、`item101` 和 N03 装备拾取一起覆盖
这批已确认的青鸾峰采集点。

## 青鸾峰攀爬

`--test-q01-climb 1` 和 `--test-q01-climb 2` 从正常移动路点触发原脚本，并在同一次游戏进程中完成下行、步行到反向触发处和上行。测试校验各方向都经历原脚本、锁控、正确落点和操控恢复。两处均以新的开始、普通取弓和步行起步。回执在 `vk-climb-height-csb-042154` 的两个子目录。

下层拾取诊断在隐藏进程中使用 `--test-q01-lower-pickup-waypoints <file>`，与 `--test-q01-climb 1 --test-object-interact item006` 或 `--test-q01-climb 2 --test-object-interact item001` 搭配，并指定 `--test-position-scene Q01/Q01`。常规路点走到上层触发点后，先在 `test-q01-climb.json` 核对原脚本下行的落点和操控恢复，再从下层按普通方向输入走到拾取点。完整下层路线到达后，才允许普通 Space 拾取，由 `test-object-interact.json` 比较使用次数和物品数量。该组合流程的实机回归待验。

`--test-q01-rest yes|no` 从私有存档走到床边，通过普通 Space 触发原休息脚本 func2099，并用方向键及回车选择。可用 `--test-q01-rest-scene N01|N02` 选择对应小屋，默认为 N01。存档必须加载到指定场景，且路点末端必须选中该场景的原休息交互区。两个分支使用同一个已损失精、神的存档副本。回执 `test-q01-rest.json` 记录选择、锁控与恢复、脚本提示以及四个角色选择前后的当前值和上限。确认分支应只补满启用角色，拒绝分支应保持原值。10201 取弓期间原脚本会隐藏 N01 的休息交互区，回放从取弓后开始。

追加 `--test-q01-rest-from-new-game --test-title-new-game` 可从空档验证 N01。回放须先正常取弓并在 10300 观察到室外操控恢复，再从正门步行返回 N01，最后选中床边原交互区。此模式核验所有启用角色的精、神在休息前后均为满值，并区分确认与拒绝的恢复提示。存档模式仍要求真实精、神耗损。

## 石沉溪洞陷阱触发

`--test-scene-trap-contact <approach> <retreat>` 从私有槽 0 的 M01/1、10600 天河站位开始。诊断先观察原怪物 m01-02-01 开始追踪，离接战距离有余量时用普通 C 放置陷阱，再以正常方向输入退回存档起点。回执 `scene-trap-contact.jsonl` 记录陷阱实际生成、怪物触发、五秒状态结束及陷阱模型退场。收到任何战斗请求即终止回放。

`vk-trap-contact-070059` 已通过。接近路线的平面坐标依次是 `(562,377)`、`(546,426)`、`(521,393)`，退回路线是 `(546,417)`、`(513.444,368.390)`。怪物进入陷阱半径后实际定身五秒并恢复。回放使用原存档副本，移动走正常摇杆输入路径，无战斗请求。

`vk-trap-input-070427` 用相同原存档截图记录了第四次布置后「气不足」的提示，以及四个陷阱到时移除后的画面。与 `inject-m01-snare-064313/trap-5.png` 的提示内容和位置一致。两边特效各自运行，截图时的粒子位置和亮度有差别。

## 石沉溪洞存档与交互

`--test-save-point-slot 1 --test-save-point-scene M01/1` 从 10600 原档副本在实际 `save1` 前发送 Space，走存档页的选择、确认和退出。`vk-m01-savepoint-074855` 写出 1 号档和 98×75 缩略图。新进程从该 1 号档冷读，实测回到 M01/1 的 10600，领队和 HUD 已初始化，操控可用。两次游戏进程均退出 0，来源 0 号档哈希未变。通用存档测试未指定场景时仍采用 M14/1。

`vk-m01-3-savepoint-075143` 从原 11400 存档副本，在 M01/3 的
`save1` 实测写入 1 号档与缩略图。新游戏进程读入后恢复 M01/3、11400
与场景操控。写档和冷读进程均退出 0。

已核对原 `GameObjs.gob`。M01/1 包含拾取 `item001/003/004/005/006/007`、宝箱 `item101/102`、采集 `item201/202` 和存档点 `save1`。M01/2 是有剧情跳转的墓室。M01/3 包含拾取 `item002/004/005`、采集 `item201/202` 和存档点 `save1`。场景拾取以各自操作回执为准。

`vk-m01-mineral-201-075125` 从剧情 10600 的 M01/1 原存档步行到
`item201`。实际 Space 交互使原使用次数从 1 变成 0，物品 3140 增加
一份。测试未移动玩家位置字段，路径收录于回执目录的 `waypoints.txt`。

拾取路线可搭配 `--test-combat-inputs --test-combat-normal`。普通战斗期间
保留路点进度，战斗结算并返回 Scene 后继续前进。M01/3 的导入存档路线
使用 `scene 3`。`vk-m01-pickup-1-item101-075812690` 实测正常打赢途中战斗、
继续步行到一层宝箱并按 Space。使用次数从 1 变成 0，物品 3006、3072
各增加一份。

已核对全部 15 份逐点回执。每次均选中目标、收到原配置的奖励，使用次数从 1 变为 0。

| 场景 | 已通过的物件 |
| --- | --- |
| M01/1 | `item001/003/004/005/006/007/101/102/201/202` |
| M01/3 | `item002/004/005/201/202` |

三层 `item202` 的首轮步行复测（`vk-m01-pickup-3-item202-080012011`）在路上触发普通战斗，保护目标的回位子任务误入接近目标的工厂并报 `Combat approach factory`。Windows VK 已将该类型交给保护子任务工厂。修复版 `vk-m01-pickup-3-item202-080457511` 由同一原存档自然触发途中战斗，正常结算、回场并采集成功。使用次数从 1 变为 0，物品 3140 增加一份，进程退出 0。两轮使用各自自然生成的战斗随机种子。

同一构建随后通过了一层 `item004` 和 `item007` 的步行复测。物品 3035、3000 各增加一份，两个物件的使用次数均从 1 变为 0，进程均退出 0。回执目录分别为 `vk-m01-pickup-1-item004-080722878` 和 `vk-m01-pickup-1-item007-080757714`。

`vk-m01-pickup-1-item001-081204083` 与 `vk-m01-pickup-1-item003-081703720` 同样通过实际拾取，物品 3000 各增加一份，使用次数各从 1 变为 0。`vk-m01-pickup-1-item102-080902563` 则进入原有 10602 剧情，达到路点测试等待上限时仍在过场，未触达宝箱。一层 `item102` 和 `item202` 的候选路线都经过该剧情触发区，补测使用完成 10602 且保有物件的 11100 原档。

`vk-m01-pickup-1-item005-081907403` 和 `vk-m01-pickup-1-item006-081916745` 均退出 0。实际拾取后，使用次数各从 1 变为 0，物品分别增加 3036 与 3035 各一份。

`vk-m01-pickup-1-item202-081943017` 从 11100 原档走通新路线，实测矿点使用次数从 1 变为 0，物品 3141 增加一份，进程退出 0。

`vk-m01-pickup-1-item102-082434882` 从 11100 原档步行到最后的宝箱，装备 3572 和 3635 各增加一件，进程退出 0。

`vk-m01-pickup-3-item002-082023395` 从 11400 原档正常步行拾取，使用次数从 1 变为 0，物品 3006 增加一份，进程退出 0。

`vk-m01-pickup-3-item004-082122729` 和 `vk-m01-pickup-3-item005-082205616` 均退出 0。两次实际拾取各增加 3000 一份，各自使用次数从 1 变为 0。

`vk-m01-pickup-3-item201-082307123` 正常打赢途中战斗后恢复路点，矿点使用次数从 1 变为 0，物品 3141 增加一份，进程退出 0。至此三层的三个拾取与两个矿点均有独立通过回执。

`vk-q01-rest-20261201-060022-915` 通过 N02 两条分支。实际站位为
`(103.63, 6.10266, 9.20322)`，选中原 `ev_Q01_N02_7`。同意时天河
从精 352／神 24 恢复至 357／39，播放 WJ063 并显示恢复提示；
拒绝时保留原值。两次均恢复操控，未启用角色的数值也保持原值。
夹具取自原 2 号档，保留精的耗损，仅用仓库序列化器在副本中将当前神
从 39 改为 24。没有改动来源档。

`vk-rest-n01-fresh-yes-062548` 和 `vk-rest-n01-fresh-no-063359` 都从
空档新游戏取弓，普通步行走出小屋，在剧情 10300 经正门回到 N01，
然后在 `(70.7316,6.7257,-7.74174)` 按 Space 选中原 `ev_Q01_N01_3`。
两次均恢复操控，满值的精、神保持原值，恢复提示仅在同意分支显示。
N02Y 在第四章 Q01Y 的流程才可自然进入。

原版高度查询服务 192 现在读取领队的实时高度。旧版 CSB 指令 42 将这个浮点高度向零截断，供原脚本选择楼层分支。首处原落点为 `(-2697,-385,808)` 和 `(-2627,-75,670)`，第二处为 `(756,-378,951)` 和 `(664,-107,832)`，四处均已实测。
