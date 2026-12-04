# 正式主角的原生动画消费者

2026-11-08。PlayerActions 的实际 ActorPlayback 在第一次选动作前，通过可选的
平台中立 PlayerPoseConsumerFactory 取得 ActorRenderer 原生动画事件消费者。
复用既有 ScriptPlayerAction 和 ActorPlayback，不另写 HOLD、混合、暂停、时钟或
动作任务规则。未装配后端的纯 CPU 测试继续使用原有路径；正式 ChapterHost
选择 ChapterSceneRenderer 的实际 slot 资源。

PlayerActions 持有独占动画 producer；首次 Select、后续 delta、混合和矩阵更新
按原事件顺序传给 librw HAnim。SampleFrames 读取同一播放器缓存，不重新计算
另一份姿态。DrawChapterSceneModels 对这类主角只绘制资源，不再 SetFrames。
根矩阵在 Camera begin 前准备，实际几何提交/alpha 队列复用原章节调度。
旧 DrawPlayer 对已有原生动画所有者明确拒绝手工调色板覆盖。

同一 CPU PlayerRoster 在切场时保留实际主角 GPU/动画资源；LoadArena 在全部
可能失败的场景资源工作完成后，转移这些资源。BindPlayer 仅复用同一个 CPU
Actor 身份的原生 slot；更换模型须先退休原生产者，不能把状态复制到别的角色。
新游戏/StopGame 仍按原所有者顺序销毁共享游戏对象。

PlayerActions 的暂停预检在改变任何实际 producer 前检查全部播放器，保留原
脚本等待、时间、AMF/消息、缓存和对象身份，暂停期间拒绝动作/更新/采样操作。
恢复先为全部实际播放器取得候选消费者，再统一重绑定，不 Select/Seek/重放。
ChapterGraphicsHandoff 把这些借用者纳入已有全资源检查点：先恢复章节和完整
Frame，再恢复主角生产者，最后提交 SceneObjects 恢复；若末端物件绑定失败，
再次退休候选主角生产者再释放候选 renderer，宿主继续冻结并允许重试。

ChapterRuntimeState 额外保留原生 slot 标志及其实际 CPU Actor 身份；此检查点
只在同一游戏 owner 生命周期内有效，不是序列化存档。CPU Actor 资产副本、
完整 ActorRuntimeState、所有 Frame/camera/cache 顺序仍按已有合同保存。
准备了根但未提交的半帧不允许捕获 Frame 检查点。

库输出依据现有 ACTOR_ANIMATION_EVENTS / HANIM_REDUCED_SINE 的公开SDK逐位
对照；本层只接实际调用者与所有权，不重写 SDK 数学或动画算法。原版整帧匹配
及第一章是独立验收，既有117像素历史门槛不放宽。NPC、怪物实际动画 producer
尚未纳入本次主角接线。具体构建/故障/图像结果以本轮最终审计为准。


PlayerActions还记录真实操作/交接范围，禁止工厂回调在创建或恢复期间重入发起交接。
CanSuspendGraphics检查整个动作操作，不只检查已存在的ActorPlayback。诊断报告的
native_pose_players来自实际播放器的消费者必需标志，不是另外维护的模拟计数。

最终复验：四名原角色的创建期间交接拒绝、恢复期间递归交接拒绝、第二个工厂失败后
重试、混合/时钟/缓存和对象身份保持均通过。实际 ChapterHost 从原 CSB 新游戏进入
首场景，恢复末端绑定失败后的回滚/重试及恢复前后 RGBA 全同通过。
Android x86_64 最终 APK 已安装，从菜单经两段视频进入 Q01/N01 第4句对白；运行报告
确认 `player_action.native_pose_players=1`、`gl_error=0`、无脚本错误。同 PID 的 EGL
context 1→2 后暂停状态和800×600截图完全一致，并通过恰好一帧的单步验证。
这不是 ARM64 手机、Switch 或原版整帧/整章验收。证据与差异图统一列在
`H:/PAL4/artifacts/librw-original-targets-20261107/player-native-animation-20261108/final-audit.json`。

后续同日已完成NPC原生姿态消费者接线及其专项验证，见
[NPC原生动画](NPC_NATIVE_ANIMATION.md)；上文“NPC尚未纳入”是主角接线阶段的范围。
