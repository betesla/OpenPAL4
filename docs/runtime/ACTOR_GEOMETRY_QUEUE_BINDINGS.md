# 角色／物件8449队列：所有者与加载期绑定

2026-11-07。接续[静态世界扇区接线](WORLD_SECTOR_RENDERING.md)。本轮已识别原实际
Q01队列的三个Clump所有者，并让生产native actor加载器暴露原加载期透明分类。
**章节主循环仍按既有即时路径绘制，尚未接入完整角色队列阶段。** 后端新增的
显式延迟提交与快照边界见[角色延迟提交](ACTOR_DEFERRED_SUBMISSION.md)，不把
分类或独立生命周期通过写成完整阶段通过。

## 原版证据

原EXE SHA256为`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`。
进程71872仍持帧，request17/18均为零额度，completed/granted保持2、clock5385787。
没有推进原版、发送游戏输入、安装新hook或调用lazy getter。

`ports/tools/original_observation/read_character_queue_clumps.py`从已有真实队列记录
取得Atomic的实际Clump，不从容量或清空后的vector猜条目；要求当前gate与capture
gate的时钟、帧数和回调数相同。所有读取在完成前逐项重复核验。

GOB识别复用现有`pal4_gob_probe.read_gob_bindings`，从实际名称树取对象地址，再读取
对象+20的Clump和+4/+8/+12/+16的name/resource-directory/model/variant字符串。
这比仅根据纹理或相似位置匹配更强：OT03有title01/title02两个资源候选，DFB1也有
item007/item008两个候选，不能仅用模型名称认定业务所有者。

| 原实际owner | 实际Clump | 总Atomic | 8449开启/真实入队 |
| --- | --- | ---: | ---: |
| GOB title01，OT03/OT03 | 0x20A7B904 | 2 | 2 |
| GOB item008，DFB/DFB1 | 0x20A7B528 | 1 | 1 |
| 已观察主角101 | 0x20A7AA98 | 131 | 117 |

上表地址只保留在诊断证据中，产品接口不包含这些地址。主角余下14项未入队，其中
9个是原默认回调、5个是8451隐藏hook回调0x663970（已有共享HideHookAtomic证据见
`docs/research/functions/0x660000.md`）；不能将14项统统跳过或强行入队，也不能把隐藏
hook回调误称为8450距离回调。

`original-world-sectors-held18.json`还确认：本帧title01的2个Atomic有10条扇区关联，
item008的1个Atomic有4条关联，而主角131项没有出现在该世界的关联中。
这是该持帧的事实，不是“所有角色永远不关联世界”的规则。后续接线须保留对象
的世界关联与显式角色渲染阶段区别，不能把所有Actor一律塞进环境遍历。

## 生产代码变化

`librw/geometry_alpha.*`仅适配librw公开Geometry/Material与已解码纹理事实，调用
既有共享游戏`OriginalGeometryHasAlpha`。它检查全部原材质槽和顶点，包括未被
BinMesh实际绘制的槽／顶点；没有复制SDK私有分类算法。

环境和角色共用这一适配器，删除了环境中重复的事实收集代码。NativeActorResource
按原prepend Atomic顺序保存分类，`ActorRenderStats::original_alpha_queue`提供拥有
存储的平台中立位列表。它不是当前混合状态、距离淡出、可见性或运行时队列记录；
不得根据某一帧alpha改变加载期绑定。

`pal4_actor_queue_binding_contract`实际读取CPK并通过librw原DFF加载器构建三个
native actor，输出全部134项分类，与原进程8449开关逐项严格对照：
title01为2/2、item008为1/1、主角为117/131，全部一致。资源和设备计数归零。
这项检查不会渲染伪造的队列帧，也不消费原版ID或顺序作为生产输入。

## 后续接线门槛

补充数值观察：三个GOB Atomic的世界球缓存与既有数学适配逐位一致（12分量）；
主角已入队117项的世界球缓存却全部为零。把这份缓存当作变换结果会出现468个
分量差异，错误比较前提及原始失败保留在`actor-queue-held18-sphere-transform.json`，
不能据此判定数学适配失败或调用lazy getter填充缓存。

共享`RwGeometryPlugin::CalculateDistanceToCamera`实际读取局部球心并以Frame LTM
计算位置。新增CPU诊断`pal4_actor_queue_distance_contract`使用持帧原版的实际矩阵、
局部球心和相机位置，调用既有数学适配与共享距离函数；原+300队列120项距离键
逐位一致，见`actor-queue-held18-distance-numeric.json`。原相机取自同一capture边界的
`environment-queue-held11.json`，held18的回执保持相同时钟/帧数。这只验证原输入上的
数值边界，尚未证明librw角色当前姿态、入队顺序或实际回调等价。

还需验证实际世界包围球、距离键、物件遍历与显式角色阶段，接入真实+268/+300/+284
队列、保存回调、加载/销毁/上下文重建。延迟命令必须持有正确的资源和姿态／外观
快照，不能依赖稍后被SetFrames、Build或销毁的调用方对象。先比较真实输入与回调，
再看整帧并排／相减；不得以当前134项分类吻合代替该验收。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/`。主要文件为
`original-character-queue-owners-held18.json`、`actor-queue-world-membership.json`、
`actor-queue-source-resources.json`、`actor-queue-binding-comparison-final.json`。
最终源码、构建、回归与平台结果见`actor-queue-binding-audit.json`。
