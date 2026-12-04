# 原始 BSP world 的资源关联检查点

2026-11-08。接续 [原生角色状态](ACTOR_RUNTIME_STATE.md)。本模块保存并恢复实际
world 绑定的缓存与角色资源顺序，不重写入场、动画、可见性或任务规则。尚未接入
完整章节的图形暂停/重绑定流程，不能视作第一章或整个 EGL 生命周期已验收。

## 平台中立接口

`SceneWorldRenderer::CaptureRuntimeState(order)` 要求调用方传入全部 live handles
的明确顺序。状态内的角色索引以此顺序解释，不使用旧地址、可复用 storage slot
或旧 native handle。内容包括：

- BSP partition/layout 的完整数值输入、原始环境 DFF 身份与缓存静态球。
- 每个实际绑定角色的完整 ActorRuntimeState、上次同步 revision、是否已发布关联，
  以及原始空间 Atomic 访问顺序对应的缓存球。
- 每扇区真实成员顺序，引用稳定的环境 layer/node 或检查点角色/Atomic 身份。
- 所有绑定角色的 original/render root 在实际 dirty list 中的相对顺序。

捕获只读取现有状态，不读取 LTM getter，不同步 Frame/世界，不推进时间。
角色捕获现在允许实际 world 注册存在；它仍拒绝尚未支持的 light/camera ownership。
角色替换仍要求先退休空间注册与 producer。世界成员有可能尚未发布，也可能保留
上次发布的球而角色姿态已更新；这些都是需保留的有效中间状态。

## 导入与所有权

`RestoreRuntimeState(state, actors)` 只接受全新的静态 world 绑定；传入角色必须
已恢复到其保存的完整数值状态，且没有空间注册。新 world 分配新的 live handles，
按输入顺序返回，旧句柄不能继续用于访问/移除。

所有检查和容器分配先于 native 注册及链表编辑：检查版本、partition/layout、原
环境流、静态球、角色身份/缓存、所有成员范围/唯一性/完整性、球与扇区集合、
pending revision 和 dirty-root 标志/顺序。成员顺序从实际检查点直接恢复；仅验证
membership 集合时排序临时副本，不排序或替换实际渲染成员。
拒绝损坏状态后，目的 world 与输入角色保持完整。

提交时只登记实际资源的所有权，**不调用 EnterWorld、updateObjectsOnly、getLTM、
动画 select/seek 或 Synchronize**。同时恢复所拥有角色根的原顺序；下一次真实
Synchronize 因而可以在原来的时点发布待入场/待更新关联。API 不接受调用方制造
的绘制候选或原版观察到的队列列表作为运行时资源输入。

为支持身份验证，SceneRenderer 保留原始环境 DFF 的不可变 CPU source 引用；
没有保留旧 GL、Frame、Engine、callback 或设备 lease。CPK 仍由正式 C++ 路径
在运行时读取，不新增 Python 离线缓存。

## 验证

`actor_world_queue_contract ... all-gobs PAUSE_INPUT world-checkpoint` 使用原始 CPK
的18个物件，分别在未发布入场、已关联但动画更新未同步、已同步、以及完成真实
帧同步后的干净根四个时点保存状态。
每轮真实销毁旧 world、角色与设备，检查 Engine 以及 Frame/Atomic/Geometry/
Texture/World/Camera/Raster/Material/Light/Clump/Dictionary 计数全部归零；新 Engine
从原 CPK 重建静态资源，再导入角色与关联缓存。没有重放根变换或入场事件。
额外用反向 handle 顺序捕获并导入，验证身份映射与 storage slot 无关。

四轮均精确保留 checkpoint，覆盖 syncDirty 留下旧 LLLink 数值而 flags 已清除的
状态；活动帧内捕获被拒绝。损坏版本/layout、错误 Atomic 球数量、重复/缺少成员、
重复 dirty root 被拒绝，目的 world 和输入角色不变；旧 handle 在新 world 被拒绝。
随后正式 native world 遍历及场景尾部提交的14381条关联/球字、120/301队列和126个
主角绘制ID继续精确匹配原版 held 记录。最终800×600 RGBA与此前章节工厂图逐字节
一致，另存未经配准的绝对 RGB 相减图，零新增差异。
该图是恢复回归，不替代原版整帧视觉验收；历史117像素差异仍开放。

证据根 `H:/PAL4/artifacts/librw-original-targets-20261107/`：

- `world-runtime-state-local-run1-20261108/`：同 Engine 内的初轮检查。
- `world-runtime-state-engine-run2-20261108/`：三轮真实 Engine 退休/恢复。
- `world-runtime-state-original-comparison-20261108.json`：严格原版数值对照。
- `world-runtime-state-image-comparison-20261108.json` 及 `world-runtime-state-images-20261108/`。
- `world-runtime-state-engine-final-20261108/`：含干净根边界的最终四轮检查。
- `world-runtime-state-original-final-comparison-20261108.json`、
  `world-runtime-state-final-image-comparison-20261108.json` 及 `world-runtime-state-final-images-20261108/`。

首次新 Engine 试跑命令早于链接结束，启动被系统以 Text file busy/126 拒绝，
程序未执行；确认构建已退出0后，另用 run2 目录执行通过，失败日志保留为
`world-runtime-state-engine-run1-20261108.log`，没有覆盖或重启构建掩盖这一记录。

完整 Linux/GL3 构建、Linux 菜单/新游戏静音隐藏冒烟通过；Android x86_64 APK
构建通过，未安装/运行。Switch34份源码/35条实际 producer 命令仅语法检查通过，
没有构建 ELF/NRO。23项既有回归22项通过；唯一历史 chapter-resources 图像失败
仍为同一117像素，环境图完全相同，与上一轮原生图逐字节一致。原有真实
ActorPlayback 六轮新 Engine 续行仍与 SDK 的1114008个矩阵分量及全部时钟字逐位
一致。以上不外推 Android ARM64/现有真机或 Apple 平台的运行验证。

## 尚未覆盖的场景所有者

本状态只保存该 world 所拥有角色根的顺序。环境 Frame、相机、未在此 world 绑定
的主角/阴影/效果及其他 world 的全局 root 顺序需要场景层统一管理。
测试重建的是实际图形资源；后续 [SceneObjects 图形交接](SCENE_OBJECT_GRAPHICS_HANDOFF.md)
已补齐真实集合/Action 的暂停、旧消费者退休和新资源重绑定，保留逻辑 world_attached
与实际 CPU 碰撞注册。Machine 任务及其他所有者、正式 GameHost/章节装配仍待完成。
当前主循环仍不默认注入对象资源工厂；UI 不迁移。跨平台构建和回归结果以本轮
`world-runtime-state-production-audit-20261108.json` 为准。
