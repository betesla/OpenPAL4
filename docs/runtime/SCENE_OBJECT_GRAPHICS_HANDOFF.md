# SceneObjects 保留游戏状态的图形交接

2026-11-08。接续 [world 检查点](SCENE_WORLD_RUNTIME_STATE.md)。本模块让已创建的
SceneObjects 在图形资源退休/重建期间继续拥有其 CPU 状态，恢复后接回新 renderer
和实际 world entry。不重建 SceneObjects、不重新加载 Action 配置或重放初始 Select。
正式 GameHost/章节装配尚未启用此流程；UI 未迁移。

## 暂停与恢复边界

`SuspendGraphics` 先预检全部真实资源及播放器：设备须在当前线程的 idle context，
没有在执行的 SceneObjects/pose 操作或未协调的外部动画借用。只读保存完整的原生
资源检查点后冻结游戏修改，解绑已有 ActorPlayback 的消费者，解除旧实际 world
条目，并释放资源持有的 root/animation/world/actor 引用。保留原来的对象、播放器、
AMF 消息、时间/暂停/完成状态、逻辑 world_attached、模型数值和 CPU 碰撞注册。
资源的外部 shared_ptr 别名只剩退休的 CPU 模型数据，不再保活旧设备。

能力不足或预检失败不会开始暂停；进入退休后若发生错误，gameplay 保持冻结，允许
继续退休剩余资源。world 的移除路径预留 free-list 空间，避免移除过程中再分配。
此接口用于有序退休；意外丢失 context 的平台通知/恢复仍需场景所有者接线。

`ResumeGraphics(factory)` 使用调用方已恢复好的 actor/world，准备全部新资源。
`RestoreSceneObjectResource` 校验模型数值、真实 actor/world 身份和绑定数量；隐藏
对象必须没有任何 SceneWorldRenderer 关联，不能只给已关联对象一个零 handle。
上层只调用平台中立接口，不依赖 Frame、GL、SDL、窗口或 native 指针。

每个准备资源的完整 ActorRuntimeState 必须与该对象保存的检查点相同，包括 key
游标/混合状态、全部 Frame 缓存、标志、球与 sampled frames。帧/姿态不是根据最终
时间重新采样出来的。全部工厂完成后再次校验，随后移动消费者并统一提交。
提交只交接 entry 的退休责任，不调用 EnterWorld、SetRoot、Select、Seek 或 Advance。
保存的图形检查点在成功后释放。

准备资源只是借用已导入的条目。工厂在第 N 个对象失败时，先前临时资源的销毁只
释放 producer，不移除已导入的 world entry；SceneObjects 仍暂停，可直接重试。
commit 是 SceneObjects 的私有无异常阶段，工厂不能提前调用。旧实际句柄不能用来
代替新 renderer 的有效 entry。

## 游戏状态与借用

- `GraphicsSuspended` 与原版逻辑状态分开；暂停不会把 world_attached 或 visible
  改成 false，`Model` 仍返回原来实际根事件发布的数值，不退回三角函数重算。
- Advance/UpdateAction、可见性、配置/研究修改、交互和音效 tick 入口在暂停或交接
  中拒绝，且在改计数/调用游戏逻辑前检查。已有正常嵌套调用仍可执行。
- 恢复保留同一 ActorPlayback 实例；getter 读取已发布缓存，未绑定时不能回退到旧
  CPU sampler。只读的 detach/rebind 预检不推进时钟、不发布内嵌动画图像。
- 资源的动画包装器跟踪实际外部借用数量。资源所属 Action 的一个消费者可由
  SceneObjects 统一退休；其他 Machine/所有者持有的消费者必须先由其真正所有者
  协调，不能强行忽略或留下旧 device lease。
- `ActorHandle` 与 `WorldBindingCount` 查询真实 SceneWorldRenderer 关联；它们不
  把设备上传容器中的 Atomic 当成游戏 world 入场。重复身份查询接口已合并清理。

碰撞/音频服务绑定的整体生命周期和其他游戏所有者由上层协调；本模块不替代
GameHost 的时钟暂停，也不会自行清理别的所有者的延迟队列、阴影或效果资源。

## 实际数据验证

`actor_world_queue_contract ... all-gobs PAUSE_INPUT scene-object-checkpoint` 从原始
CPK 建立实际 SceneObjects 与资源绑定。18个物件中7个 Action 通过共享 UpdateAction
消费观察点时间；暂停的 type5 仍只使用已验证的初始库姿态，未宣称完成 Machine
任务系统。原 DFF 碰撞几何通过已有解析器读入并建立实际 SceneCollision 注册。

在 pending entry、pending animation sync、已关联、完成帧同步的 clean-root 四个
时点，保留同一个游戏集合和各播放器，退休所有旧图形资源并销毁 Engine。每次检查
Frame/Atomic/Geometry/Texture/World/Camera/Raster/Material/Light/Clump/Dictionary
归零，再用新 Engine 导入原生资源与 world 检查点并调用 ResumeGraphics。
逻辑状态数组、原有报告、碰撞报告、播放器地址与实际模型数值保持一致。

每轮注入工厂中途失败和错误模型，检查 CPU 游戏仍暂停且新 world 条目未丢失；
首次暂停还检查外部动画借用阻止部分退休。后续真实 UpdateAction 继续运行。
额外从原 CPK Action 通过共享 SetVisible 隐藏后退休，恢复时保持无 entry，再通过
真实显示/Advance/入场/同步/隐藏回调验证新句柄生命周期和相同播放器/碰撞注册。
既有 CPU visibility/tab/action/interaction/sound 合同继续通过。

最终场景的14381条关联/球字、120/301队列及126个主角绘制ID精确匹配原版 held
记录。RGBA 图与此前原生章节图逐字节相同，另存绝对 RGB 差异图；这不替代原版
全帧视觉验收，历史117像素门槛仍开放。最终构建/跨平台结果以审计 JSON 为准。

本轮完整 Linux/GL3 构建、应用菜单/新游戏静音隐藏冒烟通过；Android x86_64 APK
构建通过，未安装/运行。Switch34份源码/35条实际 producer 命令仅语法检查通过，
未构建 ELF/NRO。既有回归22/23通过，唯一失败仍为同一117像素；当前环境/角色图
与上轮原生结果逐字节相同，无新增差异。真实 ActorPlayback 的六轮新 Engine
续行仍保持1411库命令、698次更新、92834条节点记录，1114008个矩阵分量及所有
时钟字与公开 SDK golden 逐位一致；它不是全游戏等价证明。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

- `game-graphics-handoff-engine-final-20261108/verification.json`
- `game-graphics-handoff-cpu-final-20261108.log`
- `game-graphics-handoff-original-comparison-20261108.json`
- `game-graphics-handoff-production-audit-20261108.json`

## 下一层装配

章节物件资源检查点及恢复工厂已接入上述接口，见
[章节物件资源交接](CHAPTER_OBJECT_RUNTIME_STATE.md)。本阶段当时未切换默认装配；后续正式 GameHost 已在首次
Select 前启用工厂并组合资源交接，见[宿主接线](CHAPTER_GRAPHICS_HANDOFF.md)。
环境、主相机及独立 actor 的全局 Frame 顺序已接入
[全局 Frame 检查点](RENDER_FRAME_RUNTIME_STATE.md)，并验证当前完整实际资源集合。
Machine/主角/NPC/怪物的真实所有者与阴影/效果生命周期仍需接线。原版整帧匹配、第一章流程、ARM64/现有真机与 Apple 验证状态不因此改变。
