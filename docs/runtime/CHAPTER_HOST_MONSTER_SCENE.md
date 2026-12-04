# ChapterHost 怪物场景接线

2026-11-10 最新：ChapterMonsterGameplay 已在 ChapterHost 组合真实身份域、
MonsterSceneGameplay、八怪物 actor owner、生命周期及碰撞/脚本回调；请求和
碰撞临时文档分别持有。M01 type2 沿用共享玩家过场规则，保留 leader 并进入场景，
不再误判为无玩家。隔离原包诊断已实际执行至首句对白并完成 800×600 截帧，exit0。
该夹具直接发起诊断装载并提供受控 Combat host；实际应用仍缺真实 Combat
provider，因此不代表正常路线进洞、遇敌、战斗或战后返回通过。
下文“未创建非空玩法 owner／身份域”等说法为此前历史，最新门槛是绑定真实
Combat 状态与其服务。证据及范围见 SWITCH_CHAPTER_PLAYABLE.md 最新段落。

2026-11-04更新：当前优先打通主线，L01已接入实际members读取并通过原包受控探针；下文较早的“生产者未确认／常量空列表”说明保留为历史，不再作为当前阻塞。最新状态和范围见[第一章主线推进](CHAPTER_MAINLINE.md)。完整ChapterHost入洞与战斗仍未通过。

`ArenaServices` 为每个有效装载请求分配递增场景代次。`ChapterHost::AdvanceArenaLoad` 在真实 `ArenaResources` 解析完成后，用原始 MST、pathway 记录及共享 `ArenaSource` 构造 `MonsterSceneRuntime`，随后仍调用 `ValidateArenaGameplaySupport`。被拒绝的 staged owner 在返回脚本错误前显式关闭；通过原门禁的场景才转为活动 owner。

独立集成合同默认以无资产空 arena 验证 ChapterHost owner 生命周期，明确不创建怪物或路径。原包模式接受 `--original-gamedata <path>`：确认 M01/1 的 8 条怪物记录、8 条路径、原怪物模型读取和路径 owner，再确认同一生产准备入口仍被门禁拒绝并释放 staged owner，同时保留之前的 active owner。该合同验证资源所有权接线，不代表可进入或运行 M01/1。

`MonsterSceneRuntime` 现在可接管完整的 `MonsterSceneActor` 集合；接入前检查 actor 实例 owner 身份、场景代次和句柄，并要求顺序与原 MST 名称树遍历一致，避免不同 runtime 恰好复用相同代次/索引时误接管。接管后由 `MonsterSceneActors` 持有真实 helper、actor 帧和 `MonsterSceneFrame`，统一先更新网格成员再逐 actor 推进。原版 `MonsterManager_Initialize` (`0x437B20`) 清理后读取 MST、建网格再建实例；`MonsterManager_ProcessObjects_Extended` (`0x437CF0`) 每帧先更新完整网格成员，再遍历 actor。这与现有 `MonsterSceneActors::Advance` 的网格/actor 阶段一致。`CloseActors()` 先关 actor 帧、基础运动及行为成员并释放 helper，调用方再释放这些 actor 借用的原包、碰撞、方向和场景服务，最后调用 `Close()` 销毁 movement、world 和资源 owner。关闭时仍存在未归属 helper 会拒绝并保留 runtime，可清理该 helper 后重试。

ChapterHost 对通过门禁的空场景绑定空 actor group，使用同一 world 的次级障碍查询，并在章节帧和锁定入口推进该 owner；关闭仍由 runtime 按 actor、world、资源顺序执行。M01/1 在 `ValidateArenaGameplaySupport` 处拒绝并清理；没有构造或推进 M01 actor group。共享 CRT RNG 和真实 L01 次级障碍读取已接入。`ChapterMonsterSceneOwner` 可组合实际怪物、地面、方向与 members 服务，并从真实管理器 +DC 读取资源半径和碰撞放置参数；原始 M01 八怪物的构造、MST 活动值、调度启用、回滚和关闭已通过受控合同。ChapterHost 仍需提供共享身份、真实碰撞查询、场景交互和实际 Combat 状态派发后才能提交非空 owner，不能以构造测试代替游戏入洞。

玩家锁定入口现通过 `SetChapterMonsterPursuitStopped` 操作已绑定的实际场景管理器，未绑定非空 owner 时继续拒绝。原返回路径不推进时间。脚本栈新增保留父上下文的抢占；ChapterHost 已绑定真实对白等待取消、原始世界 CSB 加载与独立模块回收，未知外部等待仍拒绝抢占，不以成功完成等待代替取消。控制器已拥有持久的原始状态 image，但分派选择、无敌效果与到期更新尚未生产绑定，不能把其当前零值视为接战门控验收。

`ChapterCombatHandoff` 已提供实际 TinyXML 请求和持久名称集合，复用共享属性写入；它仍要求真实状态注册、楼层解析、CombatSystem 属性和同步状态 3 派发。当前只完成受控交接测试，尚未进入实际战斗。最新缺口顺序见[第一章主线推进](CHAPTER_MAINLINE.md)。

新增组合合同的 `--original-gamedata <path>` 模式从 M01/1 原 CPK 构造全部八只 `MonsterSceneActor`，将其按真实遍历顺序交给 runtime owner，并用显式未绑定障碍回调检查失败关闭与 helper 回收。合同不代表主机 RNG/障碍服务或真实游戏帧已接入。

`ChapterMonsterSceneOwner` 现借用调用方持有的 `ChapterGridIdentifiers`，由实际动作构造按需消费，并跨场景保留。原版 PE SHA256 `9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`：`0x65F0D4` 读取 `0x93CF78`，写入实例 `+0x58`，`0x65F0DD` 至 `0x65F0E3` 后增回写；全 `.text` 反汇编仅发现这三处直接地址引用。该地址位于 `.data` 虚拟零填充尾部，PE 启动初值为零。间接写入及所有其他 `GridManager` 生产者仍需核实并接入同一个进程级计数器，当前不能声称完整全局顺序。原始及重排 M01 连续场景合同验证实际 helper 消费会使同一计数器继续前进。

这个计数器不是管理器或 clump 的逻辑地址。`ChapterMonsterIdentities` 可借用实际管理器图像并映射到共享 `ObjectMemory`，为同一实例的 clump 和 frame 建立可解析的逻辑视图；这些视图指向实例的播放与变换身份，不是原生 `RpClump`。actor 通过各自的存储 facade 共用地址域，按 facade 检查自有分配，最后场景检查共享存储归零。资源初始化使用视图提供的 frame 身份；碰撞回调的局部转换身份保持独立。原始 `0x437B20` 遍历 MST 时调用 `0x437AF0`，后者传 `1` 至 `0x437FA0`，实际虚表目标 `0x4427C0` 以 mode 1、extra 0 调用资源加载。调用方必须在 actor 及所有借用者关闭后销毁身份域。此域尚未由 ChapterHost 创建，其他生产能力仍须实际绑定，不能据此移除非空场景门禁。

## librw 图形资源接线（2026-11-07）

UploadMonsterGraphics 在已有章节后端时使用相同 RenderBackend 创建 ActorRenderer。
MonsterSceneGraphics 公共接口无 GLES 头；图形资源可在无旧GLES构建中消费现有播放
矩阵、变换及距离材质。部分上传失败保留已发布资源，GPU退休/重建保留碰撞与淡出借用
的 AtomicDistanceInstance 身份。正常释放要求原上下文有效；实际丢失时平台必须先通知
后端，再Abandon，之后可从新后端重传。

M01八只/M02十二只通过受控原资源渲染调用链和生命周期测试。受控活动值、原点、Z01、
可见视锥不代表真实世界进入；没有移除非空场景门禁，也没有新建替代调度循环。尚需
实际生产视锥/碰撞回调及主线场景接线。新旧渲染存在透明差异，不能用两者接近代替
原EXE验收。详见RENDER_BACKEND_MIGRATION及librw-monsters-20261107证据目录。

后续 MonsterSceneRenderServices 已把当前真实 librw 相机的视锥、实际 GPU draw
和调用方碰撞回调接到共享原渲染分派，M01/M02 受控图形合同已替换其始终可见服务。
章节实际绘制入口现通过共享原版 Player/NPC/Monster 阶段调用整组 runtime.Render，
并要求同场景图形和当前设备。后续已将渲染侧 CollisionActor 回调移回实际 actor，
不再需要 ChapterHost 另建外部渲染回调路由。ChapterHost 非空玩法 owner 的创建与
碰撞/交互/Combat 绑定仍未完成，玩法门禁保留。最新接线、生命周期及验证边界见
CHAPTER_CHARACTER_FRAME.md；相机逐位验证结果见 FRUSTUM_RENDER_SERVICES.md。

2026-11-08后续：StageMonsterSceneRuntime/UploadMonsterGraphics 已接原生怪物准备
资源的创建与一次性接管，20实例受控资源合同及实际共享渲染分派/恢复通过。此变化
不创建缺失的非空玩法 owner，不解除本文件记录的玩法门禁。原生动画接线及验证
范围见[MONSTER_NATIVE_ANIMATION.md](MONSTER_NATIVE_ANIMATION.md)。
