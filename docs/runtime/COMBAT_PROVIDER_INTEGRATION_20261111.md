# M01 实际提供者接线与验证状态

本轮推进目标仍是正常新游戏进入迷宫、完成首战并继续第一章，Switch 稳定
60 FPS 为性能门槛。下列局部组件不等于已完成战斗或整章。

## 正常流程第一处失败

`normal-route-m01-20261111-recovered/driver.json`（证据根目录
`H:/PAL4/artifacts/switch-librw-test-20261110/`）记录：正常 NewGame、实际媒体
owner、Q01 进洞进入 M01/1 后，func2002 instruction1962 发起战斗时报
`registered Combat state has no bound runtime owner`。未成功分配请求，不能把
另一个受控 fixture 的 Combat XML 当作此正常流程的成功回执。

## 当前接线组件

| 组件 | 实际行为 | 尚未完成的验收 |
| --- | --- | --- |
| CombatPropertyChainOwner | 原始 Player/2501 模型属性链及状态替换通过 | 仍需接入正常战斗循环 |
| CombatSkillExecution | 原始数据合同通过 17057→17011→17001→17006；另验证快照 82/84 字边界 | 原始 Stunt 动作和事件时序消费者 |
| CombatStartOwner | 原始 M01 请求创建两只 2501 和带原装备的 Player，到达受控 Ready 边界 | 真实 Ready、系统 platform、UI、输入、listener 尚不完整 |
| CombatWorldResources / Scene | 复用 ArenaSource 装载的同一份 BSP lease；先退休 actor/renderer 再释放 | 实际 M01 两怪物创建与错误回滚合同 |
| CombatSceneRender | 实际 BSP/环境/actor renderer，私有 renderer 的逻辑 actor 射线查询 | M01 正向 GPU 验证；effects/UI/Console/Debug 非此 owner |
| CombatRenderFrameOwner | 命名相机更新/激活、prepare、Begin/End、同步 readback | 实际 GPU frame 及失败清理合同；Present 仍由窗口 owner 负责 |
| CombatTargetInputOwner | 向共享选择逻辑提供当前战斗相机标识；M01 实际模型射线与 hover 合同通过 | 命令确认 UI 与 Ready 未完成 |

`combat-render-m01-wave5/` 保存通过的 800×600 离屏对照：场景、场景加玩家与两只
2501、绝对 RGB 差异。增加角色后 3,196 像素变化，记录到 9 次原生姿态和 28 次
原生根变换回调。应用入口也已向底层组合传递 Start session 生命周期，用于实际
world lease 绑定和退休；正常流程的服务组合仍待接入。

这些组件通过 root-owned CMake targets 集成，避免仅有源文件/语法检查却不进入
构建。原版共享算法保留在所属库中，不复制进移动层；逻辑 token 不截断主机指针。
未绑定阶段保持明确失败，不用空回调、空怪物或强制 ready 绕过。

## 验证顺序

1. 属性链真实模型状态、EAST_B 替换与析构；修复首处真实失败。
2. SkillSystem 费用/伤害/上下文顺序，区分独立 skill 与 Stunt 动作费用。
3. 原始 M01 请求创建实际 Player 和两只2501，共享 world lease 与严格退休。
4. 离屏800×600真实world/actors/native pose-root、outer frame、target hover；
   保留原图/并排/绝对 RGB 差异，不将受控其他阶段当作完整 Combat frame。
5. 完成平台 System/Scene/UI/动作/音频实际 owner 后，绑定正常 ChapterApplicationStates，
   重跑正常 NewGame→M01→战斗→结果→回场景；再做 Switch 性能验收。

性能基线/已实现候选见 `../ports/switch/PERFORMANCE_RECOVERY_20261111.md`。
完整存读档也未因75份 archive 的解析或部分状态恢复而验收。

## Shared CombatSystem frame state

The portable combat library now links the original 575F40 phase algorithm.
The typed `CombatSystemFrameState` holds alternate, result, phase, elapsed and
inactive without requiring a Win32-shaped system image. The existing native and
legacy entry points still read the original image, including phase rereads after
quick_end and result rereads after EndCombat. The typed contract uses the same
body and verifies that synchronous callbacks can change the phase and result.
The standalone O2 test (including the existing legacy cases) passed, and the
portable library linked in the GL3 host build. The platform providers for this
state are not yet bound in the normal game route.

The M01 reaction contract also passed with original game data: the target owns
z05 playback, the source sends impact/property notification, and the independent
preparation child runs separately. A target whose original model lacks z05
keeps its current playback. This verifies the reaction adapter, not the full
battle task schedule.

`CombatSceneUpdateOwner` now feeds that state into the shared 58AFD0 Scene
update and copies the normalized CombatResult to its platform transition sink.
The controlled result contract covers ordinary loss (Scene + false), alternate
loss (state 7 + no result, after script-cache cleanup), alternate victory
(Scene + true), and temporary outcome cleanup when the sink throws. It does not
prove that ChapterHost consumes the result or that Switch enters Combat.

The normal-route receipt's last_service=75 was the earlier player unlock,
not the failed Combat dispatch. The registered Combat composition contract
now initiates its request inside a Scene Update and verifies the synchronous
Scene Leave, Combat Entry, and request XML ownership with controlled providers.

IDA 58EF30 ignores the result XML; 58F0B0 reads the raw system result (+504)
during Scene Entry and uses +519 for result 2. `ChapterCombatUpdateHost` checks
the normalized XML value against the live result and queues the raw result,
preserving the distinction between result 1 and 2. The platform still needs
the actual `WorldState::Enter` services, including +519 and the retained state
monster collection. A controlled result handoff is not end-to-end Scene restore.

The linked application contract passed with the actual update owner and
application bridge: controlled Combat Leave precedes result 2 delivery inside
Scene Entry, and the registry publishes Scene only after consumption.
The ready and pointer callback providers compile in the same GL3 host build;
the pointer callback install/rollback/retirement contract passed. These
providers still require a real platform pointer hook and spatial listener.

The M01 start contract now reaches the portable Ready tail with the original
two 2501 monsters and equipped Player. It verifies phase 7 before commit,
phase 1 during combat_prepare, payload retirement, and listener reset ordering
with controlled input/listener/subscriber probes. The actual battle prepare
subscriber and device input/audio are separate bindings.

The original Stunt15001 contract passed: model 401's X01 AMF delivers uppercase
ATK once, the attached skill updates live Player HP, and actor borrows return
to baseline after consumer retirement and skill-context cleanup. X01 has no
endact marker; clip completion at frame 161 is not full action-task completion.
The existing native WorldState test also passed after extracting the shared
combat-result branch policy for reuse by the portable Scene services.

The original M01 monster reentry test passed with the native-backed renderer:
missing name returns zero; a found name leaves scene participation while
preserving the MST actor, and repeated leave/reentry and failure rollback pass.
`ChapterMonsterGameplay` now exposes the actual retained-name leave and clear
operations separately, so Scene can keep the original music-before-clear order.
The request collection's focused test passed for ordered deduplication.

The linked `CombatPrepareEventOwner` contract passed for the inactive branch:
phase 1 becomes phase 2 and dispatches the original combat_start event without
touching active effect services. Normal battles still need the active
prepare effects, the combat_start consumer, and the actual platform binding.

Normal prepare now retains the effect pair at ActorManager +384/+388 before
releasing the temporary effect handle. Its completion API uses the original
53CE/ActorManagerEffectEvents match predicate: both words must match and the
reported count must be zero. It publishes phase 2 and dispatches combat_start
before the effect group emits its generic effect_end. Controlled tests passed
for immediate inactive continuation, active waiting, nonmatching handles,
nonzero count, and duplicate notifications. The shared original effect-event
contract also passed. The active completion API still needs the actual Combat
effect group's callback and the normal combat_start consumer.

The portable playback adapter now binds the shared active-effect finish callback
to the prepare owner, before the active record is erased. The controlled
prepare contract passes. Running its retail mode with the original Effect.cpk
selects CA11 and stops in EffectSequence::Create at the unbound CameraObject
factory, before any natural completion can be observed. The retail probe
releases its request token on failure so the first resource error is reported.
This is the next observed active-M01 asset boundary; the application has not
yet selected the production Combat effect group or mode-3 start consumer.

The portable prepare owner now validates the original mode-3 SystemManager
start subscription. The native mode-1 start callback is empty. The new
SystemManager AoE adapter is part of the portable build; its focused Windows
host contract passed, covering ordered and nested dispatch, distribution and
the manager slot-4 call. It still requires actual Combat manager services in
the application; the contract does not supply a playable battle.

The mode-3 prepare callback can now resolve the same signed StartType token
that the mode-1 callback used. The linked host contract verifies the value
and dispatch order and rejects reads after the token is released. The
CameraObject factory in the original CA11 resource remains a separate gap.

The portable effect scheduler now constructs and runs the shared
StartCameraTask and StopCameraTask against an explicitly bound camera target.
The host contract passed and observes start, pause, parent inspection and
detach in order. The live combat settings adapter also compiles and links:
it reads the actual camera/ground-camera text pointer and length views, with
logical name tokens. Retesting the original Effect.cpk still stops at CA11
CameraObject creation; the task test does not create or render that object.

The EffectPlayback → EffectDialog → EffectSequence factory path now links the
portable CameraObject and forwards an explicit host factory. The controlled
prepare/task contract and the existing shared camera lifecycle contract
passed. The retail CA11 probe now reaches the explicit missing-host error:
`portable effect CameraObject host factory is not bound`. Completing this
path requires the real camera frame, snapshot and Dialog queue context; the
probe has not created or rendered a retail CameraObject yet.

The librw camera snapshot is now linked into the device library. Its GL3
offscreen contract passed against the live device camera and checked the
restored frame and frustum. The original M01 Start contract also passed with
the typed SystemManager AoE runtime: the original formula database and three
live actors consumed four RNG draws, the selected player group was set to
64, and combat_start dispatched the manager callback. The M01 fixture calls
the shared prepare distribution directly after Ready. Neither test binds
the complete retail CameraObject host or the normal application battle path.

The portable Dialog now provides its live bytes 83/88 and its actual
per-object update queue to the camera host. The sequence binds both when an
object is recreated as well as when the Dialog first attaches its context.
These borrowed values outlive sequence destruction. The linked controlled
prepare/task contract passes; the librw CameraObject host remains required
before the retail CA11 probe can exercise these bindings.

The retail prepare probe's `--inventory` mode reads CA9/10/11 and CA1–5 from
the original Effect.cpk. All eight plans request CameraObject and
StartCameraTask. The CA9/10/11 plans also list ClumpObject and ShowobjTask;
CA2/3 request RevoluteTask and CA1/4/5 request PositionTask. The complete
inventory is in the evidence root as `ca-prepare-inventory.txt`. The support
check now reports a missing camera host explicitly, and recognizes existing
camera tasks when a host factory is present, without claiming support for
other object or task types. The controlled prepare test still passes; the
retail playback still stops before creation because no camera host is supplied.

CombatSceneRender now provides a pre-frame effect hook after installing the
base CombatCamera. The original M01 GL3 fixture passed with a controlled
camera offset: the rendered frame changed while the hook applied the offset
and returned byte-for-byte to the baseline after disabling it. The 800x600
comparison frames and absolute RGB difference are in
`m01-camera-override-20261111/` under the evidence root. The controlled
offset does not validate a retail CA11 CameraObject.

The concrete `LibrwEffectCameraObjectHostFactory` is now linked in the GL3
device library, reusing the shared camera transform, position and rotation
algorithms. `pal4_ca11_camera_object_contract` passed offscreen on the
original 6,532-byte CA11 member: object 0 changed the actual librw frame,
stopping restored its matrix and frame identity, and the host count returned
to zero. The linked Revolute scheduler and controlled combat prepare contracts
also passed. The CA11 camera test runs the single object with controlled
Dialog readiness. Full CA11 playback still needs the original ClumpObject
path and actual application context. No normal Combat binding, scene return,
or Switch acceptance is implied by this result.

The offscreen probe's `--prepare` path now dispatches the shared
`combat_prepare` with the original CPK and the actual librw camera factory.
The factory validates `Attr_Class_Name`, leaving the ObjectList ID as an
instance name. It also checks for a parent before detaching a frame, fixing
the cleanup crash when a StartCamera task has already detached it. The
default settings and seed selected CA11 followed by CA5. At tick 218 the
tracked second effect naturally transitioned phase 1 to phase 2 and
dispatched `combat_start` once. One untracked effect was still active;
explicit cleanup retired the camera objects. Both probe modes passed.
This is an original-asset prepare slice with controlled settings and the
current portable Clump dummy path; live Clump gating and normal chapter
encounter/return still require separate verification.

`CombatSceneFrameRuntime` is now part of the render provider library. It
borrows the live typed phase/inactive state, a checked frame-word source and
an actual arena-frame processor. The shared `CombatSceneFrame` still decides
whether the arena runs before Combat rendering. The linked O2 contract passed
inactive, zero-phase and active-phase dispatch and rejected foreign frame,
system and manager tokens. This removes one address adapter from application
composition work; the application still needs to supply its actual frame word
and arena processor, and has not bound the complete runtime.
