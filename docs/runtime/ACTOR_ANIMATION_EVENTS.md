# 原始动画事件与共享播放器

2026-11-08。本模块连接共享 ActorPlayback 的实际动画库调用，不另写动作状态机或时钟。
章节物件已默认接入；正式主角的后续接线见 [PLAYER_NATIVE_ANIMATION.md](PLAYER_NATIVE_ANIMATION.md)。
下文资源/库数值合同不等于第一章接通，NPC和怪物实际生产者仍待装配。
UI 不在本模块范围。

最新数值修正见 [HAnim 正弦兼容边界](HANIM_REDUCED_SINE.md)：此前 180 个受控
分量差异已消除，24653 个插值/apply 样本严格通过；既有完整时间范围事件对照仍通过。

## 数据与事件边界

actor_pose_events.h 仅含平台中立的操作、插值器角色、借用 clip、数值输入/输出。
select、set_time、add_time、blend 只修改库插值状态；update_matrices 才发布原始
Frame/HAnim 和完整 clump-local skin 矩阵。ActorPlayback 在共享
UpdateHierarchyMatrices 回调中同步消费它，并缓存给 SampleFrames/Sample 与 CPU
蒙皮。getter 不产生新事件；暂停直接返回时也没有隐藏采样。未传消费者的旧路径保留，
用于未接线调用方和原有合成夹具。

消费者由已构建 ActorRenderer 创建，捕获当前资源所有者；后续 Build 属于另一个资源。
平台包装同时保留 device lease 并要求正确 context。一个已构建资源只能创建一个活动producer；
手工 SetFrames/SetOriginalPose/SetOriginalBlendPose 与它互斥，避免绘制期覆盖库缓存。
消费者没有指向调用方 renderer 的
裸指针，重建/释放调用方后仍可完成旧资源事件。它必须在设备/context 退休之前释放；
这不等价于 EGL 重建已经支持。

原始 ANM 的实际解析、首姿态、blend 与层级矩阵复用 librw。三个插值器按原始字节的
共享所有权复用已解析 Animation，保持活动源/目标为同一份动画数据；cache 只弱持有，
活动插值器各自保有明确强所有权。借用 clip 指针不被存储，原始 CPK 字节不被改写。
游戏提供选择、elapsed、暂停和blend权重；库返回其实际时间，游戏读取该结果。

## 绝对时间的已证实差异

初版用 reset+add(requested) 实现 absolute time。真实共享调用序列在回退到0.02秒时
出现544个矩阵分量差异。公开 SDK SetCurrentTime 的实际时间字为1017370384，
请求字为1017370378；第二次同请求又成为1017370378。公开 reset+AddAnimTime 对照
仅这一事件不同，其余全部一致，说明不能用“把请求值直接写成当前时间”代替库行为。

资源适配器按观察到的 delta 舍入计算 effective = current + (requested-current)，
再复用 librw 选择/采样原语，不在采样后覆盖库时钟。ActorPoseResult 返回实际库时间，
共享播放器后续查询和更新消费这个返回值。此处是公开操作边界适配，未转录匹配 SDK
私有函数；并未宣称所有时间范围或异常输入已与原版等价。

## 同源命令对照

hanim_pose_events_contract.cpp 原生侧用 C++ 直接读取用户 CPK，创建正式后端、
ActorRenderer 及实际 ActorPlayback，运行顶层 Select/Advance/Seek/SelectBlended。
消费者同步导出真实库命令及姿态。SDK 侧只执行这份命令，以公开 API 生成对应姿态；
没有复制共享动作规则。诊断资源/命令不会被游戏读取。

初步 C01/C02 序列126调用、58矩阵更新、7714节点记录通过后，又扩大到C01、C02、
J08、C07、C08的完整时间范围前进/回退；最终1411调用、698矩阵更新、92834节点记录，
1114008矩阵分量及全部时间字逐位通过。覆盖单动画前进、暂停、多次getter、回退/同值seek/端点、重启、双向blend，
以及707次getter读取、库时间读回、互斥producer和调用方renderer重建/销毁后的消费者
存活。CPU合同验证返回矩阵实际被CPU蒙皮
消费、非矩阵事件不提前改变缓存、拒绝递归修改和不完整层级。更广动作/时间范围仍需
继续扩大；人工四元数精度未解决项沿用 ACTOR_NATIVE_POSE.md。

最终证据：pose-events-final-production/verification.json、pose-events-final-comparison.json。
旧失败：pose-events-sdk-comparison-run1.json；公开绝对时间与reset对照及时间字分别见
pose-events-sdk-public-absolute.jsonl、pose-events-sdk-reset-absolute.jsonl、
pose-events-sdk-clock-trace.log。完整源码和构建/测试审计记录在同一历史证据根目录。

## 接入章节前仍需完成

### 2026-11-08：播放器消费者退休/重绑定

`ActorPlayback::DetachPoseConsumer` 释放实际原生 producer，保留游戏状态、
动画时钟、AMF 消息状态、已发布矩阵和 CPU 蒙皮缓存；`RebindPoseConsumer`
只交接消费者，不补发 select/set_time/update，不推进时间，不触发消息。
原生消费者路径与旧 CPU sampler 路径现在分别记录：解绑期间 getter 仍读最后
发布的缓存，但所有游戏动画修改在进入共享逻辑前拒绝，不会悄悄退回旧 sampler。
暂停、HOLD、restart 等修改也冻结到重绑定完成。绑定的内嵌动画图像保持不变。
活动回调内解绑/替换、重复解绑、空消费者、覆盖活跃消费者和旧 sampler 路径
转入原生路径均拒绝。调用方必须先恢复原生资源的完整状态，再执行重绑定。

CPU 合同覆盖真实消费者所有权释放、暂停/混合时的缓存、非法调用不改时钟/图像/
消息报告、递归保护，以及旧 sampler 回归。`hanim_pose_events_contract` 新增
显式 `--rebind-consumers`，在实际原 CPK 动画序列中四次释放/重新借用同一资源
的原生 producer。1411 条库调用与既有命令文件完全相同；698 次更新、92834 条
节点记录、1114008 个矩阵分量及全部时钟字继续与既有公开 SDK 输出逐位一致。
重绑定不产生额外库命令。原版公开 SDK golden 的生成范围沿用上文，不外推全游戏。

证据根目录 `H:/PAL4/artifacts/librw-original-targets-20261107/`：
`consumer-rebinding-native-20261108/verification.json`、
`consumer-rebinding-sdk-comparison-20261108.json`。

上述交接阶段只使用同一原生资源，未宣称 Engine/EGL 恢复。其后的
[原生角色状态检查点](ACTOR_RUNTIME_STATE.md) 已完成独立角色在旧 Engine 完全
退休后的数值状态事务式导入，并通过新 Engine 的逐位续行及 GPU 图像回归。
完整场景的世界成员与跨对象 dirty-root 顺序恢复仍需完成；默认章节工厂尚未启用，
UI 不迁移。

最新进展见 [SceneObjects 资源事件](SCENE_OBJECT_RESOURCE_EVENTS.md)：真实
SceneObjects 的工厂、Action/root/入离场回调已完成独立原版合同；下列章节主循环、
其他所有者和 EGL 门槛仍需完成。下方本轮整合验证是此前动画事件阶段的历史记录。

- 将真实资源工厂在首次 Select 之前注入 SceneObjects、主角/NPC/怪物所有者；复用已有
  GobMachine/任务规则，不能另建简化逻辑。
- 根变换按真实事件调用，包括同值变换；Draw 不再重新 SetFrames/SetInstance 覆盖
  HAnim 刚生成的缓存。
- AddClump/RemoveClump 按实际回调连接，保留同tick离场/入场，Camera begin 前同步，
  不能只轮询最终 world_attached。
- EGL重建要保存必要的纯数值动画/Frame缓存状态和事件顺序，清除旧 Engine、Frame、
  callback、device lease；不能让暂停对象靠getter或最终时间重采样改变姿态。
- 完成原版对象/队列/画面对照，再逐段验收第一章。当前公开SDK资源证明不能替代它。

## 本轮整合验证

23项GL3、旧路径256次进出场、16份原DFF/32次晚期失败通过。14381条世界关联、
120/301队列及126个主角绘制ID继续严格通过既有原版held记录；没有向原进程发新输入
或帧额度。此前5586条双向混合记录仍逐位通过。四张资源/局部世界图与上轮基线
逐字节相同，均保存800×600绝对RGB差异图，无配准；不把回归图当原版整帧验收。

Linux/WSL实际菜单和新游戏通过；Android x86_64 APK编译通过，ADB设备与mDNS列表
均为空，未安装/运行。当前这一套运行依赖目录仅有x86_64，不能宣称已编译ARM64。
Switch28项仅语法检查通过，未生成ELF/NRO。Apple验证按用户选择暂缓。
1800人工四元数输入仍有180个分量差异，严格检查仍返回1，未跳过或放宽。
详见 pose-events-production-audit.json 与源码快照；整体目标仍未完成。


## 实际主角GPU绘制合同

actor_world_queue_contract 原生模式追加 event-player，可让观察点的主角通过实际
ActorPlayback Select/Advance 生成姿态，而非直接调用绝对姿态入口。首次选择在实例
根变换前，实际Advance在根变换后；随后经过正式 Render、延迟队列、调用方/世界退休
和GPU readback。消费者也在队列flush前释放，全部原生资源计数归零。

该模式的14381条世界关联、120/301队列及126个主角绘制ID仍严格匹配保存的原版
held记录。800×600局部世界图与此前原始姿态基线逐字节相同，绝对RGB差异图为零；
不作配准，不将局部回归图当作完整原版GPU帧验收。GOB当前仍沿用先前原始姿态入口，
本合同也不是章节主循环已经采用事件消费者。

证据：pose-events-player-world/verification.json、
pose-events-player-world-original-comparison.json、
pose-events-player-world-image-comparison.json、
pose-events-images/shared-player-absolute-rgb-difference.png。
