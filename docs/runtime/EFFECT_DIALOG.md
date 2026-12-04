# 原特效 Dialog 生命周期

本模块服务于原 CPK→CSB→游戏回调主线，不增加 CS→CSB 编译器。`EffectDialog` 位于公共 C++ 运行时，不依赖 Android、Switch 或 GLES；GPU对象仍由绘制层管理。

## 已接边界

复用 `DialogObject::StartPlayback/PreparePlayback/ResumePlayback/PausePlayback/ResetRuntimeState/StopPlayback/UpdatePlayback`，不另写生命周期状态机。所有权分类结果为 OWNERSHIP_REVIEW_REQUIRED；本轮 IDA 重新核对 62A1D0、62A900、62A9F0，并沿用已核对的 62A370、62A5B0、62A620、62A6B0、629660。源处理器的 Pause 名称容易误导：62A620 实际先 PreRender，再 BeginWaiting，开始执行任务。

- `Prepare()` 调原 Start，首次 Prepare、缓存后 Resume。仅准备容器，不推进任务。
- `BeginWaiting()` 调原 Pause，准备粒子后启动原 GOM 等待关系。
- `AdvanceTasks()` 调原 Update。自然 ready 时立即原 Reset，真正销毁任务容器，隐藏对象并从 primitive 更新队列移除，保留对象资源供重播。
- `AdvanceObjects()` 仅遍历登记的对象。与任务更新分开，允许后续 EffectSystem 按原帧阶段调用。
- `Stop()` 调原 Stop，清容器、设置 timed 模式并返回最大原 duration。粒子停止新增发射但继续模拟；不把它替换成 Hide。隐藏会冻结，不能用于这段耗尽期。
- Reset/Cleanup 的 ProcessEffectEvent 是出队，Activation/Resume 是入队，使用不同适配器避免同名接口混用。

EffectSequence 提供分阶段任务接口。它在构造时已创建被引用的粒子/圆柱，Dialog 复用这些 owner；尚未证明与原工厂延迟创建时机完全一致。记录/帧/容器使用局部受检查 token 映射，实际所有权由现代容器和 unique_ptr 持有，不截断 64 位指针、不重建 VC6 私有树或 SDK 对象布局。任务借用目标；释放对象前必须真正销毁任务容器。

`MessageTask` 仍走共享 `MessageTask::LoadString/Start`，保留原 XML 文本复制、对象 ID 查询和 facet 发送顺序。`EffectParticleMessageTarget` 只给 RTK 粒子提供 Message capability：使用原 `RtkPrtStdAtomicTaskSlotResolver` 的 `MessageTask` slot `+56`，将 ID 读请求交给父 Dialog，再以 Dialog parent owner `1` 把文本送入已有 `EffectDialog::BindMessageSender` 路径。Combat `EffectPlayback` 的绑定接着把该消息交给实际效果组 listener；这条路径发送 `ATK`/`ENDACT`，不会将 particle finish 或 effect completion伪装成消息，也不会直接触发 Skill。粒子仍是视觉 target，Message adapter 不创建 nested EffectObject、Playback owner或计数。

当前 focused contract 检查原粒子 facet `owner+56`、共享 MessageTask `ID`/文本调用，并通过一个实际 `EffectPlayback` 的父级 listener 收到 `ATK`、`ENDACT` 和相同的 effect handle。该合同本轮只完成了严格语法检查，尚未运行。BillBoard/Clump 的 MessageTask consumer尚未在便携 Sequence 找到独立 owner，因此 preflight 不把它们报告成已支持。

## 父级与限制

粒子和圆柱持有本地矩阵及父级矩阵，使用公共列主序 affine 乘法传播到最终绘制矩阵。Dialog 本地位置、旋转、缩放复用既有 InstanceMatrix 数学边界，尚未独立证明与原 SDK 数值完全等价。非有限值、非 affine 矩阵明确拒绝。

裸 Dialog Stop(detach=true) 仅脱离父级；原句柄 UpdateContent 在脱离前保存世界 LTM 并在之后恢复，这属于尚未接入的句柄层。本类没有伪造这一步，也不拥有 active/pending/pool 定时器。

以上是早期 H_077 合同的范围。现在 CameraStart 概率通过共享 `DialogObject::StartPlayback` 使用注入的实际 CRT 随机流；低、高样本和概率为 1 时的抽样次数合同已通过，日志 `H:/PAL4/artifacts/combat-mainline-20261111/effect-sequence-facets-root-20261112.log`。H_077 的 EFT 没有根属性，原 LoadConfig 默认 DistanceClip=true；该次原包测试显式应用 Jeffect001 的 GOB DistanceClip=0 覆盖，不能把模板默认值当成 0。

## 验证与未完成项

主机全套 54/54 通过；后续增加配置拒绝与任务初始化失败清理后，定向序列/生命周期测试再次通过。覆盖未开始时不执行、自然结束出队/容器销毁、缓存重播、父级变换、停止继续耗尽、脱离父级、非法引用/配置/时间步及失败清理。独立 EffectSequence 的透明死槽仍保留；耗尽检查实际 alpha，而非要求槽数组为空。

原 Effect.cpk 的 H_077 读取三对象十任务，180 帧自然 Reset，缓存重播 created 保持粒子 2/圆柱 1；Stop 返回 2 秒，随后原粒子模拟耗尽并 Reset 出队，析构 live=0。报告位于本地 `H:/PAL4/objs/pal4-android/prepared-data/H077-dialog-host.json.dialog.json`；不是原 EXE 数值对照。

Android arm64-v8a/x86_64 和 Switch ELF/NRO 编译验证覆盖公共代码。本轮没有部署新 APK，也没有在设备运行 Dialog 层；设备最后验证包仍为 9771。原完整剧情基线仍为 302C 的 21 句/136 调用，停第 97 个调用类型 8。

后续原 EffectHandle、active/pending 和缓存已接，见[原句柄与GOB显隐](EFFECT_PLAYBACK.md)。实际 SceneObjects 调用另行验收；初始环境效果、洞穴剧情、战斗和离开青鸾峰仍未完成。
