# 章节物件图形资源交接

2026-11-08。接续 [SceneObjects 图形交接](SCENE_OBJECT_GRAPHICS_HANDOFF.md)。
本层将章节真实资源工厂与已有 Actor/world 检查点接通。只覆盖章节物件资源域，
不是完整场景、游戏存档、意外设备丢失恢复或第一章验收。UI 未迁移。

## 所有权与调用顺序

1. 在帧外且提交队列已清空时调用 `CaptureObjectRuntimeState()`。
2. 由真正的所有者退休其他动画借用，再调用同一个 SceneObjects 的
   `SuspendGraphics()`；上层负责停止游戏时钟、声音及其他所有者。
3. Clear/销毁旧 ChapterSceneRenderer，退休其他设备资源后销毁设备。
4. 在新设备上创建空 ChapterSceneRenderer，调用 `RestoreObjectRuntimeState()`。
5. 把 `ObjectResourceRestoreFactory()` 交给原 SceneObjects 的 `ResumeGraphics()`。
   其余所有者从各自的真实新资源恢复借用。
6. 每帧仍须在 BeginFrame 之前 PrepareObject，由正常相机/世界同步继续运行。

检查点是不透明的内存对象，保留原始 Scene/Actor 数据、原始 UVA 字节、物件完整
ActorRuntimeState、名称/类型/arena actor 身份和完整 world 关联/顺序。恢复接口
没有 ArenaSource/文件读取参数：不重新从 SD 提取、不访问离线生成的运行时缓存。
UV 字典由保留的原始字节重新交给 librw 创建；现有 Evaluate 是绝对时间求值，
没有额外需要重放的持久插值游标。CPU EnvironmentDistanceState::Binding 继续由
原 owner 共享，保留材质/插件历史，不调用 ResetClump。该 owner/距离引擎及原
Actor 的资源读取服务必须继续存活；这不是可跨进程序列化的存档格式。

物件映射只使用 arena actor 索引和新 world 的 ActorHandle。包含隐藏及未绑定的
actor，不把可回收 backend slot 或旧 handle 当作对象身份。未入场的隐藏物件
恢复后保持没有 entry，随后共享 SetVisible/UpdateAction 使用新实际资源回调。

恢复先建立完整候选章节，导入原始 world 缓存后才替换空 owner。恢复工厂只准备
新绑定；由 SceneObjects 完整校验后提交。工厂中途失败不会移除已导入条目，
可重试。未恢复全部旧绑定或资源尚未提交时，章节禁止开始绘制/再次捕获。
普通工厂不能替代 resume；恢复后的物件集合若需重新创建，先正常释放并重新
LoadArena。Clear/替换场景会使旧工厂失效。

## 明确未覆盖的边界

本接口拒绝章节内已有 player/effect 资源，避免只保存物件就静默遗失其他所有者。
环境/相机/未入 world 的玩家/阴影/效果等全局 Frame dirty-list 交叉顺序尚未
完整保存。当前仅恢复 world 所属物件根的相对顺序，不以整帧相同替代这个门槛。
真实 Machine 任务、主角/NPC/怪物所有者及正式 GameHost 的默认工厂/首次 Select
装配还未启用；不通过旧 ChapterGraphicsServices 混入第二套 3D 所有权。
存在原始 sequence.xml 时仍明确拒绝，不能把尚未接线的 loader 当作空列表。

## 验证入口

`actor_world_queue_contract ... all-gobs PAUSE_INPUT chapter-object-checkpoint`
使用原 CPK 的 18 个物件、原 SceneObjects 和实际 Action 播放器。两轮完整 Engine
销毁/重建，涵盖待同步更新及完成真实帧后的干净根。另测隐藏 Action 的无 entry
恢复、实际显示/更新/同步/隐藏；空检查点、覆盖活跃资源及工厂中途失败/重试。
同一个 SceneObjects 的报告/状态/Action 地址保持不变。独立 player 由探针自身
实际 owner 协调，不宣称已接通章节主角生命周期。

最终数值/图像/平台构建结论记录在证据根
`H:/PAL4/artifacts/librw-original-targets-20261107/` 下本轮 audit JSON。
图像比较同时保存未配准的绝对 RGB 相减图。原版整帧历史 117 像素差异和匹配
动画时间门槛继续开放，不能将本次资源恢复回归当作第一章或全平台等价证明。
Apple 验证延期；Android 现有依赖仅 x86_64，不能外推 ARM64 或手机运行。
Switch 仅编译器语法检查，不生成应用 ELF/NRO。

## 本轮结果

最终两次全新 Engine 退休/恢复、隐藏 Action 真实可见性回调、失败重试通过。
14381 条 world 关联/球字、120/301 队列、126 个主角绘制 ID 与既有原版 held
记录精确相同。当前恢复图与前一轮原生图 RGBA 字节完全一致，绝对 RGB 差为零。
23 项 GL3 回归 22 项通过，唯一失败仍为历史 scene-actor 的 117 像素，无新增差异。
Linux 完整构建与隐藏静音菜单/新游戏冒烟通过；Android x86_64 APK 构建通过，
未安装/运行。Switch 34 份源码、35 条实际 producer 命令语法检查通过，未生成
应用 ELF/NRO。构建沿用 O2/符号及 j6，不启用 O3/LTO/fast-math。

本轮完整审计：`chapter-object-checkpoint-production-audit-20261108.json`。
对应原版数值比较、图像相减、回归、平台日志及源码快照均在上述证据根，历史
基线未替换。正式 GameHost/其他资源所有者及全局根顺序仍按前文保持未验收。


## 后续全局 Frame 层

同日补上独立的 [全局 Frame/主相机检查点](RENDER_FRAME_RUNTIME_STATE.md)。它以完整
实际资源集合协调根顺序，覆盖 BSP 绘制批次、环境、隐藏/未入场 actor 和主相机，
并拒绝遗漏的干净根。上面的“全局根顺序尚未完整保存”描述本物件域接口自身的
范围；两层组合的实际验证见新文档/审计。真实游戏其他所有者与默认 GameHost
仍未启用整套恢复，不据此改写原版整帧或第一章验收状态。


内部 player slots 与 immediate 特效渲染资源的后续章节资源域检查点见
[CHAPTER_RUNTIME_STATE.md](CHAPTER_RUNTIME_STATE.md)。原物件域限制仍保留；新增
资源域接口也不等于 GameHost、独立怪物/阴影或已丢失 context 的恢复已接通。
