# NPC 的原生动画消费者

2026-11-08最初接线提供平台中立的 `NpcPoseConsumerFactory(arena_actor_index, const Actor&)`。
后续正式 ChapterHost 已改为提供完整 `NpcSceneResourceFactory`，由同一实际资源提供
动画、根和世界事件；见[NPC世界资源](NPC_WORLD_RESOURCES.md)。独立动画合同保留
仅姿态工厂。姿态工厂索引对应实际 arena Actor，
不等同于 NPC 集合索引或可复用的 GPU 槽位。工厂在首次 Select 之前借用
ChapterSceneRenderer 中同一模型的 `ActorRenderer::OriginalAnimationConsumer`；
原 CPK/DFF/ANM 读取、动作选择和消息读取仍由已有资源链负责。

SceneNpcs 继续拥有原 ActorPlayback，NpcActions/NpcWalks 继续借用它。原共享
ScriptPlayerAction、暂停、restart、HOLD、完成令牌及每帧一次的时钟推进规则未重写。
渲染消费者只执行原生库事件，不另建 NPC 动作任务或游戏时钟。纯 CPU 合同可不提供
工厂；提供了工厂但返回空消费者时明确失败，不静默回退。

## 绘制和生命周期

最初仅姿态路径在 Camera begin 前准备根矩阵并使用 DrawAnimatedNpc；正式世界资源
路径已将根更新放回真实初始化/移动事件，Camera begin 前只准备外观，由世界遍历提交。
采样仍读取同一个播放器的姿态缓存供距离/外观消费。旧DrawActor对原生producer拒绝
绘制时覆盖调色板，世界绑定还禁止重复显式绘制。上层未增加平台渲染类型。

SceneNpcs.SuspendGraphics 在修改前检查全部 producer，分离原生消费者后冻结
更新、显隐、移动和采样入口；现有脚本/动作队列与播放器本身不重建。ResumeGraphics
先准备全部候选消费者，再重新验证和统一绑定；创建候选失败会释放已准备消费者，
保持冻结并允许重试。操作内回调及恢复工厂递归发起交接均拒绝。

ChapterRuntimeState 保存 arena Actor 的原生动画标志和实际 CPU Actor 身份，
同时保留已有完整资源/插值器/Frame 检查点。ChapterGraphicsHandoff 先退休 NPC
生产者，恢复候选 renderer 后再重绑；若后续物件绑定失败，重新退休候选 NPC 和
主角消费者，随后释放候选资源。不会重新 Select/Seek 或重放任务来制造恢复结果。

## 验证范围

`pal4_npc_native_consumers GAMEDATA N01|Q01 NEW_OUTPUT` 使用原 CPK 的两个实际
场景及全部五个 NPC：N01 的201J，以及Q01的408、236、223、236J01。测试显式
激活这些实际对象，并让已有 NpcActions 的 J01 阻塞任务跨越新 Engine 恢复；这属于
受控生命周期输入，不是剧情或 AI 完整回放。验证播放器/任务/缓存、全部原生 Actor
状态、全局 Frame 次序、恢复图像、回调重入、部分工厂失败重试及任务继续完成。
N01 场景图像可能不显示隐藏几何，因此不把该截图作为该模型独立可见性验收。

测试记录实际消费者产生的动画事件，公开 Windows SDK oracle 通过 `--model MODEL`
读取同一原 DFF/ANM 并回放这些事件。五个模型的729504个矩阵分量、60792个时钟值
逐位全同；没有重写或复制 SDK 私有动画算法。SDK 是开发对照依赖，不进入移动/Linux
运行包。原 EXE 整帧一致性仍是独立门槛，不以 SDK 输出或恢复前后相同替代。

最终证据索引：
`H:/PAL4/artifacts/librw-original-targets-20261107/npc-native-final2-20261108/production-audit.json`。
Linux 实际入口、Android 和 Switch 的构建/运行范围以该索引为准。
上述是首次姿态接线检查点；NPC的生产世界资源和怪物原生动画已有后续接线，分别见
[NPC世界资源](NPC_WORLD_RESOURCES.md)和[怪物原生动画](MONSTER_NATIVE_ANIMATION.md)。
完整原版混合队列/画面、第一章、ARM64/硬件性能与历史scene-actor图像门槛仍开放。
UI不在本模块迁移范围。
