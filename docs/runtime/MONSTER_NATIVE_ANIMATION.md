# 场景怪物的原生动画资源

2026-11-08。目标是使现有 SceneMonsterInstances/MonsterSceneActor 的同一个
ActorPlayback 驱动 librw 原生动画，避免在 GPU 上传时重选动作、复制时钟，或绘制时
回写手工采样的骨骼。游戏行为、碰撞、任务、动作选择与随机源仍由已有共享模块负责。
本层没有复制 RenderWare SDK 私有动画实现。

## 创建与分层

怪物的资源和播放器先于正式 MonsterSceneGraphics 创建。新增独立的
MonsterRenderResources，在平台渲染设备有效的同一线程上，为每个实际实例准备
ActorRenderer，并在 ActorPlayback 构造时提供其 OriginalAnimationConsumer。
即使模型资产共享，每个实例仍有独立的原生层级/插值器/消费者。

SceneMonsterInstances、MonsterSceneResources 和 MonsterSceneRuntime 只接收
平台中立的 MonsterPoseConsumerFactory。工厂输入是带 generation 的实际实例句柄
及其稳定 CPU Actor 身份，不是 Windows 指针、GL 对象或另外猜测的模型索引。
原 CPK/DFF/ANM 继续走既有内存资源链。纯 CPU 合同可不提供工厂；提供工厂但返回
空消费者时失败，不静默改走旧采样。

StageMonsterSceneRuntime 创建这批准备资源；UploadMonsterGraphics 将其一次性
交给匹配的图形 owner。接管前检查完整实例集合、generation、CPU 模型身份、
实际 producer 和设备，提交阶段只移动已有资源。失败的部分场景构造会释放实例
回调及准备资源；已接管的工厂不能再次创建或接管。它不持有游戏时钟或行为任务。

## 绘制与退休恢复

MonsterSceneGraphics.Draw 对原生 producer 读取同一播放器的帧缓存供距离外观使用，
不再 SetFrames 覆盖原生骨骼。现有共享 MonsterSceneRenderServices 和原渲染分派
仍决定活动、视锥、绘制、动画处理及 CollisionActor 回调顺序。
当时根变换仍沿既有Draw/资源路径。后续已把实际初始化/运动Frame事件接入原生根，
正常绘制不再回写根矩阵，详见[怪物原生根节点](MONSTER_NATIVE_ROOT.md)。
实际世界扇区进入/离场和完整混合队列仍是后续工作。
后续已修复章节几何队列未转发到怪物绘制的问题，并验证延迟命令资源所有权；见
[怪物共用几何队列](MONSTER_GEOMETRY_QUEUE.md)。这不关闭上述世界成员与原版整帧门槛。

退休检查实际 producer 是否处于操作/姿态发布中，随后分离消费者并冻结动画/移动。
资源恢复先创建全部候选 ActorRenderer，导入原有指针无关检查点，再为原播放器批量
重绑消费者。工厂失败和递归交接不发布部分 producer，可重试；不重新 Select/Seek
重放游戏动作。图形资源创建/恢复/绘制期间的重入释放或注销也在修改前拒绝。

Capture/Retire/Restore 用于计划性恢复。Release/Abandon 保留 CPU 实例和距离状态，
但原生 producer 会分离/冻结，不能以一次全新 Upload 代替插值历史的恢复。未实际
拥有 GPU 资源的图形对象销毁时，不会退休其它准备资源所借给实例的消费者。
意外丢失上下文仍要求平台先通知后端，不能据本模块宣称任意 context loss 精确恢复。

## 验证

`pal4_monster_checkpoint GAMEDATA NEW_OUTPUT --native` 使用原 M01/1 的8个及
M02/1 的12个实例（401、402、405、407、408五种模型）。原资源和完整共享怪物对象
均真实创建；为观察模型，测试显式激活、选择动作、移到原点并禁用距离优化。
这属于受控图形夹具，没有运行 AI、接敌或整段剧情。

- 首次第二个资源创建失败的清理、准备工厂重入拒绝、正式暂存/接管入口和零 RNG
  消耗通过。正式入口的非空资源接管不等于解除 ChapterHost 非空玩法门禁。
- 20个实际播放器及距离 owner 身份、插值器/原生资源/全局Frame状态、两次部分
  恢复失败重试、动画候选失败/重试和回调释放拒绝通过。
- 18组单实例和2组实际共享渲染分派画面，在同一设备恢复前后逐字节相同。
  全部附并排图和绝对 RGB 相减图。
- 实际消费者的事件流交给公开 SDK 回放；20实例、873036个矩阵分量、72753个
  时钟值全同，包含144次实际混合事件。遍历的是这些模型确实存在的指定动作，
  缺失动作未计作通过。SDK属于开发对照依赖，不进入移动/Linux运行包。
- 19项相关CPU合同、Linux实际菜单/新游戏及既有NPC/章节宿主回归通过。
  既有23项图形回归中22通过，历史scene-actor的117像素门槛仍失败。

另保存了20组旧采样/原生路径诊断图；两侧分别拟合相机，并非严格同相机或原EXE
视觉门槛，且全部存在非零差异。它们不作为原版视觉验收或“修复全部差异”的证据。

Android最终x86_64 APK已安装并从正常菜单进入N01第4句，原生NPC仍为1，怪物为0
（该实际场景经原包验证为空）。同PID EGL1→2、NPC/脚本/随机/相机及新增怪物计数
保持、暂停画面零差、单步和继续更新通过。正数20实例的原生渲染/暂存验证来自Linux
组件，不表述为Android已跑过洞穴。Android ARM64、Switch硬件及性能尚未验收。

Linux/Android/Switch状态报告新增 native_pose_monsters，直接统计实际播放器的
PoseConsumerRequired 标志；退休期间仍计数，不表示当前回调仍借用着 GPU 资源。
Switch本轮仅53条真实生产编译命令的语法检查，无应用ELF/NRO；Apple环境按用户
决定暂缓。UI未迁移。

最终索引与源文件哈希：
`H:/PAL4/artifacts/librw-original-targets-20261107/monster-native-final-20261108/production-audit.json`。
原EXE匹配姿态的整帧对照、实际世界成员关系/队列、非空玩法接线、第一章以及所有
平台的完成审计仍开放，不能由本轮 SDK 数值或资源恢复通过替代。
