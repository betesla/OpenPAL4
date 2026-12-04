# 全局 Frame 与主相机运行时检查点

2026-11-10：[场景 shadow 接管](SCENE_SHADOW_ADOPTION.md) 已接通实际姿态根
消费者，但批量资源域及本层完整 Frame 集合尚未覆盖 shadow，拒绝保护保持。

2026-11-10：[binding 检查点](SHADOW_BINDING_CHECKPOINT.md) 已能在新逻辑身份域
恢复 mask 并等待真实根服务重绑；本层尚未收集其 Frame，完整性拒绝仍有效。

2026-11-10：[mask 组合恢复](SHADOW_MASK_CHECKPOINT.md) 已覆盖其实际相机及已发布
颜色，但尚未加入本层 Frame 完整集合和跨 owner 顺序；完整性拒绝不变。

2026-11-10：[shadow actor/light 协调快照](SHADOW_ACTOR_CHECKPOINT.md) 已支持真实
借用姿态资源的共同重建。本层尚未收集其 light/camera 与跨 owner 顺序，因此
原完整性拒绝保持；不能只把 shadow actor 加入数组就宣称全部 Frame 已覆盖。

2026-11-10：相机数值 codec 已拆为 `RenderCameraNumericState`，主相机组合状态
继承并保留原 fog/ambient/pose 验证。阴影双相机可单独恢复，但尚未参与本层完整
所有者集合/全局交错顺序，原完整性拒绝保护保持；见
[阴影相机组件检查点](SHADOW_CAMERA_CHECKPOINT.md)。

2026-11-08。接续 [章节物件资源交接](CHAPTER_OBJECT_RUNTIME_STATE.md)。本层补上
world/actor 检查点没有覆盖的环境、BSP 绘制批次、隐藏/未入场角色和主相机之间的
全局 Frame dirty-list 顺序。它不替代游戏所有者的暂停，也不保存 UI、GPU 像素、
声音、效果模拟或未接入的阴影资源。

## 平台中立装配

`RenderBackend::CaptureFrameRuntimeState(scenes, actors)` 接受调用方明确排序的完整
实际资源集合，返回 `RenderFrameRuntimeState`。场景/角色索引及 Frame 树索引是
语义身份，不保存旧地址或 native slots。调用者可通过 ChapterSceneRenderer 的
同名入口加入章节内部全部 scene/actor/player，再传入独立外部 actor（例如主角）。

捕获在当前 context 的帧外主目标上执行，必须已完成 present，不能有选择中的
离屏目标或未协调的其他当前 camera/world。先收集全部实际 Frame：世界批次、
环境完整层级、角色原层级和 render hierarchy、主相机。检查其唯一性、父根归属
以及数量与 librw 实际 Frame::numAllocated 一致；因此未列出的干净根也会拒绝，
不能只扫描 dirty list 就宣称全部所有者已协调。阴影 light/camera 及额外 owner
未显式登记时明确失败，不丢弃它们或使用占位资源。2026-11-10新增带实际 shadow
owner 列表的显式接口，完整性、局部顺序和三端验证见
[SHADOW_GLOBAL_FRAME_CHECKPOINT.md](SHADOW_GLOBAL_FRAME_CHECKPOINT.md)。章节接线尚未完成。

保存内容：

- 每个原始场景的 DFF 身份或 BSP partition/layout 身份、Frame 父索引与完整
  modelling/LTM/flags/privateFlags，以及实际 Atomic-frame 映射、flags、局部/世界球缓存。
- 所有 actor 的 original/render 根快照；其余动画、调色板、world 关联由已有
  actor/world 检查点负责，须先恢复。全局层不重新采样或重放动画。
- 主相机实际 Frame、视窗/偏移/近远雾平面、projection、zScale/zShift、flags、
  共享 CPU RenderCamera pose、主目标尺寸/采样中心约定、ambient 数值及当前
  camera/world 是否为本设备所有者。回调、World/Frame/Engine/GL 指针由新对象保留。
- 相机已初始化的 view/frustum/corners/bounds，以及已生成的设备矩阵数值。
- 实际全局 dirty-list 的完整原顺序。角色不在 world 内也参与，不能只恢复可见者。

## 未初始化缓存与库边界

上游 Camera::create 不初始化 viewMatrix、frustum 或 devView/devProj，dirty flags
也不能说明过去是否生成过缓存。librw 新增两个有效性位：create/clone 的新对象
初始化为 false；真实 cameraSync 完成后标记 frustumCacheValid，真实 GL3 矩阵
生产者完成后标记 deviceMatricesValid。不改变任何原有数学、遍历或事件顺序。
未初始化带以 optional 缺省保存，绝不读取；缺少 frustum 的状态必须仍有待执行
的相机对象同步。RawMatrix 只保存 32 个 float 字，不复制 padding 或 native 对象。
2026-11-10补充：zScale/zShift同样由真实calczShiftScale生产后才保存；新增
depthMappingValid在create/clone的新对象为false，由原near/far生产者置true。
未生成的深度带以optional缺省，恢复不填零或重算。多NPC夹具暴露的旧读取错误及
冷/暖/毒化测试见 [NPC_SHADOW_BATCH_CHECKPOINT.md](NPC_SHADOW_BATCH_CHECKPOINT.md)。
这些有效性位不进入原始 Camera stream 格式，不是原 SDK 私有算法的替代实现。

## 恢复与失败语义

先在新设备/新资源恢复原来的 actor/world 检查点，再调用
`RestoreFrameRuntimeState(state, scenes, actors)`，最后恢复游戏消费者并继续帧循环。
资源仍以相同语义顺序输入。章节包装器可将原来的物件与显式外部主角统一处理。

全场景的资源/拓扑/数值、目标/ambient owner、dirty-root 唯一性/完整性、标志与
角色局部根顺序全部验证并完成临时容器分配后才发布。损坏状态不能部分改变环境
或相机。合法全局顺序必须与已经恢复的每个 actor 自身根顺序一致；本层只恢复
所有者之间的交错顺序，不覆盖不同的 actor 检查点来制造一致。

提交仅移除已验证的现存 dirty links，写回已验证数值，并按原顺序重新链接。干净
Frame 的旧 LLLink 内容不作为是否在链表中的证据。没有 getLTM/transform/Select/
seek/EnterWorld/Synchronize/camera setter/额外 beginFrame。新库的回调与资源指针
继续归新对象；OpenGL uniforms 与其他设备状态在下一次正常 beginFrame 中设置。
本检查点不保存渲染目标像素，不是跨进程持久化格式。

## 验证与限制

`actor_world_queue_contract ... all-gobs PAUSE_INPUT chapter-frame-checkpoint` 使用原
CPK、同一批 SceneObjects/Action 与已观察顶层输入。两次真实 Engine 退休/重建，
分别覆盖首次相机缓存未初始化/待同步根和完成真实帧后的已生成相机缓存/干净根。
保存/恢复的完整全局状态直接相等。另覆盖隐藏 Action、实际显隐/更新回调。
遗漏主角、重复资源、未登记的干净根、活动帧捕获、损坏版本/拓扑/非有限矩阵或
裁剪值/目标尺寸/actor 根/dirty-list/缺失相机缓存被拒绝；失败前后实际状态相同。

这是当前实际资源集合的完整 Frame 证明，不代表所有游戏所有者已装配。真实
Machine 任务、主角/NPC/怪物/阴影/效果生命周期、默认 GameHost 首次 Select 前
的工厂注入及 host 时钟暂停还需接线；不据此启用不完整的设备丢失恢复。
UI 未迁移，Apple 验证延期。原版整帧匹配时间与历史 117 像素门槛保持开放。

本轮实际运行、图像相减、平台编译与源码快照的最终结论见
`H:/PAL4/artifacts/librw-original-targets-20261107/global-frame-checkpoint-production-audit-20261108.json`。


## 本轮最终结果

两轮新 Engine 各自覆盖 5730 个实际 Frame：三个 scene 资源分别为 465/4744/151
个，剩余归真实角色与主相机。冷缓存时 506 个脏根顺序逐项保留；完成真实帧后
脏根数为 0，view/frustum 与设备矩阵带均有效且逐字相同。完整捕获结果的比较
包含 CPU pose 的 float 字（区分正负零），不比较 native padding。隐藏 Action
及损坏检查点失败不改变现场状态；角色局部根反序拒绝实际执行 1 次。

原版 world 关联/球字 14381 条、120/301 队列及主角 126 个绘制 ID 精确相同。
本次恢复图与前一轮原生结果 RGBA 字节一致，绝对 RGB 差为 0；23 项回归 22 项
通过，唯一失败仍为历史 scene-actor 的 117 像素，基线未替换。真实 ActorPlayback
在六次新 Engine 续行后仍以 1411 个库命令/698 次更新、92834 条节点记录、
1114008 个矩阵分量及全部时间字逐位匹配公开 SDK golden。

Linux 完整构建及隐藏静音菜单/新游戏冒烟通过；Android x86_64 APK 构建通过，
未安装/运行。Switch 39 份源码、40 条实际 producer 命令语法检查通过，无应用
ELF/NRO。代码、测试及平台审计均保存在前述证据根；正式 GameHost 与其余真实
所有者仍未因此启用不完整恢复。


内部 player slots 与 immediate 特效渲染资源的后续章节资源域检查点见
[CHAPTER_RUNTIME_STATE.md](CHAPTER_RUNTIME_STATE.md)。原物件域限制仍保留；新增
资源域接口也不等于 GameHost、独立怪物/阴影或已丢失 context 的恢复已接通。

2026-11-10：全局渲染检查点新增真实设备雾状态：通用模式、开关、RGBA 颜色及
start/end/density/constant factor 的原始 float 字。捕获直接读取 librw 当前状态，
完整验证后通过无分配的缓存 setter 发布；不是未参与渲染的镜像字段。SDL、EGL、
Android 的独立实际 backend 捕获→修改→恢复→捕获均相同，损坏模式在修改前拒绝。
此项不扩大活动阴影恢复许可，也不代表雾画面跨驱动验收通过；Android 仍有顶行
覆盖和颜色数值差异。实现、图像门槛和失败证据见 [SCENE_FOG_RENDER.md](SCENE_FOG_RENDER.md)。
