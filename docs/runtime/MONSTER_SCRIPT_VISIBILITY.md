# 怪物脚本离场接线

目标是原包M01 func2002的首次战斗前剧情。最新验证须以本文末列出的执行产物为准，
不将隔离洞穴诊断当作正常新游戏或完整战斗验收。

## 原版与共享代码

5D5640的false分支按顺序设置active0、调用431B90 CleanupBuffers(notify1)，
再执行51CB70脚本角色离场。true分支是恢复场景，不能按函数名称反转布尔含义。
当前复用ScriptMonsterVisibility、MonsterBehaviorManager::CleanupBuffers和
GameArenaScriptCharacterCallbacks::Leave；没有新增另一套游戏算法。

`MonsterSceneRuntime::FindActor(name)` 先要求完整 actor group 已绑定，再用
`SceneMonsterInstances::Find` 的原始 MST 名称索引解析 handle，并映射到真实 live
actor；MST 中有记录但没有 actor owner 属于错误，不会返回伪造 token。
`MonsterSceneLifecycle::LeaveScript(name)` 对应原 `WorldState::RemoveMonsterByName`
（IDA `0x58F080`）：未找到返回 0，找到后把该 actor 自己的 manager token 传给既有
`LeaveScript(handle)`，后者继续调用共享 `GameArenaScriptCharacterCallbacks::Leave`
并返回其结果。它不另建 MonsterManager、不直接更改 owner 身份，也不代替脚本 hide
分支先调用的 `CleanupBuffers`。
原始 M01 重入合同现在同时检查大小写敏感的 MST/live actor 对应、缺名返回 0、命中后
共享离场结果与重复离场的 owner 保留；target 为可选的
`pal4_portable_monster_script_reentry_tests`，需传入原始 `gamedata`。

CleanupBuffers从monster_behavior_manager.cpp移至共享monster_behavior_cleanup.cpp。
仅收窄所需的处理器、任务、变换和历史接口；PC/native构建仍引用同一源文件。
移动端使用原有MonsterObjectMembers、实际事件调度器／任务队列、原始MST出生位置
及MonsterEncounterStorage释放历史记录。清理后的+6D0为空是合法状态；原始组件
owner和+654仍保留，不能伪造一个非空节点规避帧验证。

MonsterSceneLifecycle执行共享离场回调，清理实际CollisionActor、场景碰撞登记、
角色绘制登记和现有8450材质状态。非空怪物阴影／武器／附加特效资源仍要求真实
owner；未支持时明确拒绝，不空成功。怪物日常绘制仍走MonsterSceneGraphics的
显式队列，不据此声称加入原版RpWorld。

## true分支场景重入（2026-11-10，验收待根任务）

true分支现由MonsterSceneActor的实际动画、行为、CollisionActor及已上传渲染器，
调用共享`GameArenaScriptCharacterCallbacks::Enter`。`manager+0x0c`按原回调转发给
Virtual72，不把该字段地址当作值。场景属性阶段使用原MonsterBaseMotion恢复拥有的
CollisionActor；脚本碰撞几何缺席时由真实DFF形状owner重新Register，已登记时Sync
相同形状，不生成重复句柄。动画restart保存并恢复完整原值。

原调用顺序仍是AddClump、SetClumpProperties、restart、RenderCamera、Virtual72、
ProcessClumpAtomics、ProcessAtomics、ProcessAtomicsFinal和最后的属性初始化。portable
AddClump只调用MonsterSceneGraphics::Register，启用既有renderer的队列分发，不执行
NativeArenaWorldClumpBinding，也不表示已插入RpWorld。现有M01/1组合fixture给出的
`State.words[6]`为0，会走AddClump；这只是fixture值，不是原版运行时字段的独立读取证据。

Monster资源帧要求+12/+13阴影相机描述为零，故共享RenderCamera走GameResourceFrameView
的零资源返回0分支；一般场景相机绘制仍由ActorRenderer处理。非零阴影描述及+0x530
附加效果没有portable owner时明确拒绝。ProcessClumpAtomics验证已准备的ActorRenderer
和AtomicDistanceInstance；实际几何和材质分类由其正常Draw路径消费。ProcessAtomics
使用同一个AtomicDistanceInstance对保留的clump视图重放共享8450 ProcessClump，恢复
离场ResetClump移除的Atomic回调。新注册的collision、graphics、8450和motion状态在
后续回调失败时按进入顺序的逆序回滚，已存在的owner保留。

root正在重跑真实M01场景重入检查；当前实现尚无验收结果。此前未绑定重入的状态属于
历史；不能把本次实现描述为完整第一章、战斗或原版RpWorld成员关系已通过。

服务252沿用ScriptPlayerRotation::SetAngle和既有PlayerRotation适配，编号查找
不改变领队，保留目标角色X/Z旋转和位置，发送同一个真实PlayerNotifications完成通知。
非法编号沿共享原版返回路径无操作。NPC旋转仍由原有明确边界拒绝。

## 执行证据

`H:/PAL4/artifacts/switch-monster-hide-20261110/`：

- build1保留误用PC广接口桩导致的链接失败；已用共享窄接口替代该临时方案。
- flow3和android-flow2均自然通过服务121，停在instruction82/service252。
  重复离场、缺失名称、真实行为／碰撞／绘制消费者及清理后的零时间帧回归通过。
- collision-contract3是原有真实M01资源碰撞／淡出生命周期回归，不证明可玩战斗。
- 服务252后续接线、PC共享清理旧合同和双端最终路线结果见final-audit.json；
  flow4／android-flow4均执行3150次绘制，15条对白、1141条移动、编号转向及玩家／
  怪物场景状态逐字节一致。26项旧管理器合同、Linux／Android player合同、
  原M01碰撞合同通过；11项Switch和11项Android ARM64语法检查通过。
  未构建APK／NRO，不替代Switch实机验收。

## 下一实际边界

func2002 instruction529的giSetObjectVisible("Jeffect001",true)加载原始特效ObjectList，
此前在EffectSequence::Create拒绝普通StripObject（原factory63E310、对象0x12C）。
该对象现已接入共享规则、真实纹理与绘制消费者，独立实绘及双端合同见
[EFFECT_STRIP.md](EFFECT_STRIP.md)。当时两端仍停在同一指令，原H_081的下一个
必需工厂BillBordObject（63E3D0、对象0xA8）尚未绑定，完整Jeffect001尚未播放。
后续已接PC的EffectSystemObjectF／EffectVisualObject与真实场景相机，并修正原包粒子
寿命范围被错误拒绝的限制。当前缺Sound3DObject及PlaySound3DTask，完整H_081仍未播放；
这些声音依赖随后也已接通，最新两端续跑到instruction705／Jeffect002／PositionTask，
17条对白、1324条移动记录一致，完整H_081独立任务及真实PCM生命周期通过；详见
[EFFECT_SOUND.md](EFFECT_SOUND.md)。上面的Sound3D未绑定状态属于历史。
不能标为dummy、跳过Jeffect001或伪造特效完成。
root完成上述重入检查前，不更新当前剧情位置或战斗请求的验收状态。完整第一章和
战斗流程仍需单独验收。

2026-11-10 根任务复验：原始 M01／1 资源的 librw hide／show、实际碰撞／绘制恢复、
动画和精确 restart 回滚已在 Linux 离屏通过，见
`H:/PAL4/artifacts/switch-librw-test-20261110/reentry-linux3.log`。同一受控迷宫续跑
越过1889到 func2002 instruction1958（未绑定服务128），5043次绘制，显隐回归通过。
此新增结果尚未在 Android／Switch 验收，不代表已触发战斗。
