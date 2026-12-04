# 怪物追逐状态机与外层帧

## 当前 ChapterHost 集成与实跑（2026-11-12）

下方2026-10-29“尚未接入 ChapterHost”仅描述当时组件探针，已由当前集成取代。
ChapterHost 现在使用真实场景管理器、网格、玩家/障碍及战斗服务。
实际新游戏路线已以初始装备完成五次随机战斗，五次真实结算并返回场景；
完整第一章仍未验收，不能由组件探针或随机胜利替代剧情战斗。

`ordinary-sdl-pursuit-owner-shortcut-20261112` 和后续
`ordinary-sdl-cg-late-root-shortcut-20261112` 已在普通行走触发的 func2003 中
实际执行服务80、停止追逐/返程并切到 Q01 回忆（story10601）。
此前 `pursuit outside movement frame` 的同步返程重置已通过真实路线，
复用 scheduler 的 owner 作用域，不额外推进模拟帧。
最新首错转为 NPC 定位 service274；追逐停止不再是当前主线首错。

2026-10-29 `shared-world-player-source` 将原数据库和角色 CPK 加载的玩家、`MonsterPlayerView`、原洞穴怪物、地面及世界线段查询组合：M01/1 和 M02/1 均检测到玩家逻辑身份、查询追逐目标并完成返程，600 帧报告在主机与安卓模拟器逐字节一致。玩家位置、怪物活动/返程标志及路线由探针设置；球体障碍候选为空，交互和战斗仍由受控测试服务提供，未执行 CSB 或真实玩家输入。复查：`pal4_monster_path_behavior_tests shared-world-player-source <gamedata> M01 1 <报告.json>`。尚未接入 ChapterHost，不能据此开放怪物场景门禁。

2026-10-29 原包多怪探针新增 `shared-world-collision-source`：复用现有 NPC 行走的 `WorldSegmentBlocked`，从原世界 BSP 和地面 DFF 加载到内存，选择跨地面面的受控路线以实际触发怪物基础运动的线段查询，再运行 600 帧。M01/1 查询 3 次、M02/1 查询 7 次，各有 1 次阻挡；主机与安卓模拟器报告逐字节一致。其路线和玩家状态由探针控制，路径辅助对象的球体候选仍显式为空，交互和战斗仍为受控服务；这仅验证当前共享查询的组合，不证明原版障碍采集、完整怪物场景或战斗。复查：`pal4_monster_path_behavior_tests shared-world-collision-source <gamedata> M01 1 <报告.json>`。

2026-10-29 新增共享 `MonsterSceneFrame`：先遍历整个网格并向调用方索取每个 helper 的实际障碍候选，再依次推进传入的怪物帧；拒绝空候选提供器、不同网格、重复或空怪物帧以及重入。执行中异常可能已推进部分状态，调度器进入失败态，调用方必须重建场景。主机与安卓合同覆盖上述边界及服务异常；原 M01/1、M02/1 受控多怪探针使用该调度器，600 帧报告与旧调用方式及两端逐字节一致；Switch 场景库交叉编译通过。调用方仍须提供真实场景的完整怪物列表与障碍、玩家、交互和战斗服务；尚未接入 ChapterHost，不解除非空怪物门禁。

2026-10-29 新增 `shared-world-source` 原包探针：M01/1 八只、M02/1 十二只共用一套路径、空间网格、方向缓存和受控随机流，每帧先更新网格再逐只更新管理器，运行 600 帧后逆序释放。两场景峰值均有 4 个活动网格成员，主机与安卓 x86_64 模拟器报告逐字节一致，释放后 helper、成员和关联数均为零。命令：`pal4_monster_path_behavior_tests shared-world-source <gamedata> M01 1 <报告.json>`。玩家不活动，障碍候选、交互、脚本及战斗服务均受控；这不是实际战斗或 ChapterHost 接入验证。

2026-10-29 原包组件探针改为使用 `MonsterSceneResources` 持有怪物、路径和读取器，再组装实际组件。M01/1 八只及 M02/1 十二只在主机和安卓模拟器的受控巡游、追逐、返程与释放报告逐字节一致。仍逐只创建受控世界，玩家、静态障碍、交互和战斗服务不是真实场景；ChapterHost 门禁保持。

MonsterPursuitFrame组合原4317F0、433850和4344F0，同一管理器上的移动事件、任务队列、实际播放器、接敌探测、路径/返程与基础运动共用一个入口。它是场景宿主所需组件，尚未接入ChapterHost。

## 拥有者与调用

调用方提供实际管理器/源/行为子节点的稳定逻辑token，以及实例、MonsterMovementBehavior、MonsterBaseMotion、地面/墙体和IMonsterPursuitSceneServices。组件内部创建同一管理器的接敌/路径服务，检查运动、实例与源绑定；借用依赖必须活得更久。

每帧先更新完整空间网格，再调用AdvanceAfterGrid。不要再额外推进事件队列、动画或基础运动。原外层活动/定时分支保持；原追逐分支先于事件队列，最后基础运动更新。重入和损坏的历史范围会拒绝，服务异常后拥有者失败，不回滚部分状态；仍需显式Cancel清理剩余helper。

## 事件与任务生命周期

开始追逐时，原ClearEvents通过实际调度器拥有者删除模糊事件及其条件文档，再Cancel同一实际任务队列；已进入的辅助行为按原Release保存并释放，不留下另一套并行巡游。修改只允许发生在该管理器的活动帧内。

返程到达/超时重置时，原函数清理旧事件/队列，再按不可变源定义恢复模糊事件；恢复使用之前由原加载器解析的实例定义。重置还通过统一变换绑定恢复源位置/朝向，选择原待机动作。条件文档按新事件重新创建，不复用已删除文档。

没有行为子节点时，原4344F0不会重新启用事件；不能为使测试通过补造模糊行为。没有模糊定义但有子节点时可以恢复启用位，事件集合仍为空。

## 必需场景服务

受控角色/目标快照、玩家忙状态、对象交互、战斗位置分派、战斗初始化、历史字符串清理、组动作脚本和场景距离触发均为必需接口，无空成功实现。ClearHistoryRecord对应原历史字符串释放；旧接口SetRecordErrorFlag名称保留用于兼容，不把它误当成只写一个标志。

本组件已接好这些调用的位置和顺序，真实场景实现仍待接入。资源schema/UV/影子更新仍由MonsterBaseMotion的必需服务承担。原状态机核心与旧stub已分离，主工程/native/package源列表同步；本轮未重新验证完整Win32管理器。

## M01脚本服务

M01源`func2003`首个调用是无参`giMonsterStopPursuit()`；原始`M01.cs`为SHA256 `b67da7310c48d2c187f4fb6247cd920c587fe281f07fb5c3e35be4c6a9ad4ccd`，见`MAINLINE_SCENE_WAYPOINT_INPUT.md`。注册原型及原handler `0x5d3e10` 见`../docs/functions/0x450000.md`；真实M01 CSB调用dispatch为服务80。`GameServices`校验无参数并绑定到`SetChapterMonsterPursuitStopped(host,true)`，由当前Arena的`MonsterSceneRuntime`逐只调用已有`MonsterPursuitFrame::SetPursuitStopped`。非空Arena缺少匹配、活动的scene owner会抛错，不会只写诊断标志。

恢复沿用原`giPlayerUnLock()`服务75。`GameServices`的75绑定执行`UnlockPlayer`；既有controller reset服务会调用`SetChapterMonsterPursuitStopped(false)`并清除追逐停止标志，不新增恢复ID。CPU集成合同覆盖服务80/75与ChapterHost scene owner、无80 owner时的拒绝；`--original-gamedata`合同从原`script.cpk`装载M01 CSB并执行`func2003`到后续未绑定的PlayerLock边界，确认服务80先到达并设置场景owner。该原包合同只覆盖首个停止服务，不声称整个函数已运行完成。

## 验证

主机4项回归及安卓独立合同通过。生成模型实际走巡游→追逐→返程→恢复巡游，验证helper保存/释放、事件删除/重建与条件文档重新创建、动画选择、活动门、重入拒绝、战斗回调的先位置后初始化顺序、场景服务异常与清理。这里战斗回调为显式受控服务，不是实际战斗验收。

原M01/1八只共730帧、M02/1十二只共1066帧：直接读取原CPK中的怪物/路径和既有模型/碰撞缓存，等模糊任务实际进入后触发追逐/返程；没有模糊定义的怪物也按原状态分支探测。两端完整报告逐字节一致。

原资源探针每次只为一只怪物建立受控世界，随机流、新内存、玩家/目标、停止时机、资源服务、世界碰撞、组动作/距离触发与交互均受控。它未执行CSB、真实组动作、GPU或战斗，也未证明真实场景管理器初始化正确。非空怪物场景门禁保留；APK/NRO安装包未替换，未自动操作游戏。

证据：H:/PAL4/objs/pal4-android/prepared-data/chapter1-original-runtime/monster-pursuit-frame-probe。

下一步需要真实管理器初始化、场景服务与ChapterHost/渲染接线，以及CSB接敌、战斗与第一章流程。发布仍为新运行时加用户原资源，测试缓存不随公开包分发。

新增resource-frame-source探针已对原包确认无动态资源的20只怪物接入[原资源更新](ACTOR_RESOURCE_FRAME.md)，其余场景服务与初始状态仍受控；不改变上文旧探针的验证范围。

`component-lifetime-source` 的缓存目录参数可设为 `--original`：模型、纹理、ANM、动作附属数据和地面/墙体均从原 CPK 读取到内存。主机与安卓 x86_64 模拟器使用同一原包，M01/1 八只共 730 帧、M02/1 十二只共 1066 帧，组件构造、资源更新、受控追逐/返程与释放报告逐字节一致；主机原有组件合同测试通过。该探针仍逐只创建受控世界，玩家、随机、静态障碍、交互、组动作及战斗服务不是真实场景，未执行 CSB 或 GPU，也未证明多怪管理器及章节宿主已接通。

```
pal4_monster_path_behavior_tests component-lifetime-source <gamedata> --original M01 1 <报告.json>
```

2026-11-12服务80验证：HOST 构建完成；`pal4_chapter_host_monster_scene_host_contract` 无参数 CPU 合同及 `--original-gamedata /mnt/i/Games/original/gamedata` 均 exit0。原 CSB 合同只证明停止服务已到达真实 owner，后续 PlayerLock 使用显式未绑定边界，不当作整个回忆剧情通过。

2026-11-12实际停止追击续测：`ordinary-sdl-service80-shortcut-20261112`已越过未绑定服务错误，但真实返程立即重置分支报 `pursuit outside movement frame`。原入口/空集合合同未覆盖此分支。现让脚本控制通过现有scheduler WithPursuitOwner作用域借用同一manager/processor，不调用Advance、不移除原停止/返程判定；新增碰撞成员已解绑时的同步返程重置合同；完整path0/1、random3、追击/返程/清理合同与HOST构建已通过，真实路线正在复测。
