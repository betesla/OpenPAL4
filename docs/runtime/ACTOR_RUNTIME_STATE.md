# librw 原生角色的设备独立状态

2026-11-08。接续 [动画事件消费者](ACTOR_ANIMATION_EVENTS.md)。本模块完成独立
原始 DFF 角色在旧 Engine 完全释放后，用新 Engine 恢复原生缓存的资源边界。
尚未接入章节的完整场景/EGL 恢复，也没有迁移 UI。

## 分层与所有权

上层仅使用 `ActorRenderer::CaptureRuntimeState/RestoreRuntimeState` 和
`ActorRuntimeState`；类型不包含 RenderWare、GL、SDL 或操作系统对象。
状态持有原始 DFF/ANM 字节与数值，不保留旧插值器、Frame、callback 或 device。
原始文件仍由正式 C++ CPK 路径读入内存，不增加离线缓存依赖。
这是同版本进程内的设备重建检查点，不是用户存档或稳定的磁盘格式。

数值矩阵保存 12 个浮点字和原始 flags，忽略原生 Matrix 未初始化的 padding；
恢复时 padding 清零。它与 CPU sampled matrix 的齐次 word15=1 是不同表示。
实例矩阵的同值变更判定也只比较上述数值与 flags，不再以 memcmp 读取原生
padding；否则恢复前后的 padding 差异可能改变 spatial revision 的更新判断。
保存/导入均不通过 getLTM、seek、setCurrentAnim、updateMatrices 或游戏事件重放
重建缓存。新插值器只绑定新 Engine 注册的公开开源库 callbacks，并将索引转为新
ANM 数组中的 key 引用。

保存范围：

- CPU sampled frames、实例矩阵、geometry flags、original-pose 与 spatial revision。
- 原始索引 Frame 的 modelling/LTM、object flags/private flags。
- 原层级 flags 与已发布矩阵；独立有效性标记阻止读取尚未初始化的矩阵。
- target/from/to 的原 ANM、duration/time、next-key 索引、各节点 key1/key2 和
  q/t 数值，包括 blend 对第二源四元数的符号修改。
- 实际 render root/node Frame、各实际 palette，以及全部原始 Atomic 的 flags
  与 local/world bounding-sphere 缓存。
- 两个自有 root 在全局 dirty list 中的相对顺序。成员关系以 HIERARCHYSYNC
  标志判断，不读 syncDirty 后可能过期的 LLLink 链接。

## 恢复条件与事务性

设备包装层要求当前 context 且没有活动帧。恢复前必须释放动画/root producer、
deferred draw owner、world 注册和活动 light；借用主皮肤的 shadow actor 暂不支持。
捕获允许已注册 world 的角色，以便世界检查点在退休前统一保存缓存；尚未支持的
light/camera owner 仍须先退休。此放宽只作用于只读捕获，恢复条件不变。

恢复在未发布的候选 renderer 中执行。原 DFF 字节及 hierarchy 映射必须匹配；
geometry 只能改变已支持的 LIGHT/MODULATE 位。索引、矩阵数量、有限数、key band、
原 ANM 相邻 key、dirty-root 顺序和 hierarchy 布局全部校验。失败销毁候选，现有
renderer 不替换；成功才交换 owner。恢复不会借助 CPU sampler 覆盖原生姿态。

场景 owner 应先停止动画推进并保存状态，再解绑 ActorPlayback 消费者、退休旧
渲染器/设备；新设备恢复资源后，才 RebindPoseConsumer。此交接不产生额外动画
命令或消息。只要仍有未释放的资源/消费者，旧设备就不会提前销毁。

## 验证与证据

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

`hanim_pose_events_contract --restore-engine` 在实际 ActorPlayback 序列中重建
Engine 六次，包括首次发布前、暂停、混合源选择后、实际混合中及后续完整动作
扫描。每次检查旧 Frame/Atomic/Clump/Geometry/Texture/Dictionary 计数归零且
Engine 已退休；完整数值状态在新 Engine 恢复后相同。
1411 条库命令与 SDK 原输入文件完全相同；698 次更新、92834 条节点记录、
1114008 个矩阵分量和全部时钟字继续逐位一致。公开 SDK golden 是库边界证据，
不是原 EXE 全游戏验收。

`actor_runtime_state_contract` 另用实际原 CPK、原观察相机/实例参数做静音隐藏的
800×600 GPU 对照。九个检查点覆盖初始 bind、C01、暂停、双向混合、中间混合、
端点和 restart。无重建/每点新 Engine/重建后即时读回共18组图像比较全部相同。
每组均保存未经配准的绝对 RGB 相减图。额外验证：选中动画但尚未发布矩阵时的
新 Engine 恢复与继续更新、活跃 animation/root producer 拒绝、活动帧捕获拒绝、
损坏 DFF/Frame/key/dirty order/render node 导入后的现有资源完整保留。
GPU 合同还检查 Material/Camera/Light 计数归零。

主要证据：

- `actor-runtime-engine-final-sdk-comparison-20261108.json`
- `actor-runtime-engine-events-final-20261108/verification.json`
- `actor-runtime-engine-gpu-final-20261108/verification.json`
- `actor-runtime-engine-image-comparison-20261108.json`
- `actor-runtime-engine-images-20261108/`（包含绝对 RGB 差异图）

首次构建因 upstream rw.h 无 include guard 发生重复声明，内部 codec 改为在
调用方 rw.h 后引入；失败日志 `actor-runtime-state-native-build-20261108.log`
保留。未修改库算法、精度门槛或图像基线。

最终共享目标完整构建通过。Android x86_64 APK 构建通过，留档为
`actor-runtime-state-android-x86_64-20261108.apk`，未安装/运行，不能外推 ARM64。
Switch34份源码/35条实际 producer 编译命令仅语法检查通过，没有构建 ELF/NRO。
Linux 应用静音隐藏菜单/新游戏冒烟通过。23项既有GL3回归22项通过；唯一失败
仍是历史 chapter-resources 图像基线，当前环境图完全相同、主角图仍为原117像素
差异（bbox388,295..415,332），与上一轮输出逐字节相同，无新增差异。
另复测真实章节工厂合同，14381条世界关联、120/301队列及126个主角绘制ID继续
精确匹配原版 held 记录；本轮未向原进程发新输入或帧额度。
总审计入口为 `actor-runtime-engine-production-audit-20261108.json`。
最终复核修正上述实例矩阵比较后，`actor-runtime-engine-events-padding-20261108`
与 `actor-runtime-engine-gpu-padding-20261108` 重新通过；全部27份RGBA读回与此前
检查点逐字节相同，原版世界合同继续精确通过。该修正后的 Android APK、Switch
变更编译单元语法检查与源码快照均在总审计的 final_padding_review 中单独记录。

## 完整章节仍需接入

独立角色的状态恢复不能恢复原 BSP world 关联、跨角色/世界的全局 dirty-root
次序、scene render queue 和 SceneObjects graphics binding。下一步由场景 owner
统一保存/退休/重建/重新关联，不重放游戏 visibility/actions 或重采样暂停缓存。
还需真实 Machine/任务与主角/NPC/怪物 owner 接线，再启用默认章节工厂。
原版整帧历史117像素差异和第一章验收仍开放；本模块的零差异不覆盖这些门槛。
Android ARM64/实机、Switch 实机与 Apple 验证状态另行记录。

后续 [world 关联检查点](SCENE_WORLD_RUNTIME_STATE.md) 已补齐实际世界成员、pending
状态及所绑定角色根的顺序，并通过四轮真实新 Engine 与原版数值对照。环境/相机/
未绑定角色的全局顺序，以及实际游戏所有者图形交接，仍需场景层完成。
实际 SceneObjects/Action 的交接已有后续实现和独立验证，见
[游戏对象图形交接](SCENE_OBJECT_GRAPHICS_HANDOFF.md)；正式装配和其他所有者仍待完成。
