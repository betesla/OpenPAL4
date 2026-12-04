# SceneObjects 的原生资源事件接线

2026-11-08。接续 [动画事件](ACTOR_ANIMATION_EVENTS.md)。本模块连接真实
SceneObjects 的 Action、根变换和进出世界事件；后续正式新游戏已启用资源工厂，
不能据此宣称第一章或完整原版画面已通过。

真实章节 renderer 的工厂、准备和帧入口已通过固定观察点，见
[章节物件工厂](CHAPTER_OBJECT_FACTORY.md)。正式宿主/EGL接线与验证边界见[宿主图形交接](CHAPTER_GRAPHICS_HANDOFF.md)。
独立角色恢复及实际 world 成员/pending/角色根顺序已有资源层检查点，见
[world 关联检查点](SCENE_WORLD_RUNTIME_STATE.md)。真实 SceneObjects/Action 的
[图形暂停与重绑定](SCENE_OBJECT_GRAPHICS_HANDOFF.md) 已有独立严格验证；其他所有者
的后续装配见上述宿主文档；第一章尚未验收。

## 模块边界

`actor_root_events` 只传递 identity/scale/rotate/translate/update_objects，返回
modelling 矩阵，不读取 LTM。它通过 `GameResourceManager::RebuildClumpFrame`
复用现有游戏 Frame 重建顺序及角度规范化，没有重写变换算法。适配器拒绝包围盒、
包围球和次级 Clump 操作；这些仍属于实际资源所有者。

`SceneObjectResource` 是平台中立接口。`BindSceneObjectResource` 持有实际
ActorRenderer、SceneWorldRenderer、独占根/动画消费者和真实入场句柄。
消费者不暴露 librw 指针，且能保留原资源至延迟队列 flush。资源须在图形设备及
Engine 退休前释放；这还不是 EGL 重建方案。

SceneObjects 在首次 Action Select 前创建资源并注入已有 ActorPlayback，复用
GobAction::ApplyConfigValues；初始化 pause 在配置前设置，保留隐藏 default-play
对象的原版语义。初始根变换在可见性处理前执行。AddClump/RemoveClump 的实际回调
直接调用 EnterWorld/LeaveWorld，不轮询最终可见性，保留同 tick 退场再入场。
析构及构造失败回滚会解除已入场绑定。CPU 消费者读取该资源生成的 modelling。
`UpdateAction` 复用已有 GobAction 更新入口；全场 Advance 保留原有最终碰撞批同步。

## 入场同步的公开 SDK 证据

公开 SDK `pal4_world_entry_sdk_oracle` 实测单扇区世界：依次 AddClump A、B 后
成员列表仍为空；读取 A 的 LTM 也不建立成员关系。首次 CameraBeginUpdate 后为
A、B；移除 A 后为 B；再加入 A 时仍为 B；第二次 CameraBeginUpdate 后恢复 A、B。
证据为历史根目录的 `world-entry-sdk-observation2.jsonl`。这只是受控生命周期证据，
不是所有 SDK 世界行为已覆盖。

因此 librw 世界适配器的 AttachActors 只注册实际根和句柄，不急读 LTM 或发布扇区
关联。`Synchronize` 在 Camera begin 前消费 librw 的真实 dirty-root 顺序，统一发布
待入场和变更资源。DetachActors 同时支持待同步与已关联对象，不能留下稍后复活的
关联。晚同步仍显式拒绝，不能用 ID 排序、最终状态扫描或放宽比较来补偿。

早期 `scene-object-events-world-original-comparison.json` 的成员顺序失败保留。
修正后的 `scene-object-events-world-original-comparison-run3.json` 严格通过：
14,381 条关联及成员顺序、sphere 数值、120/301 队列候选/距离键/回调顺序和
126 个主角绘制 ID 一致。18 个实际 CPK 物件经生产资源工厂接线；7 个 Action 通过
真实共享 UpdateAction 消费观察到的顶层时间。暂停的 type5 Machine 仍采用此前
验证的初始姿态加载，不能计为 Machine 任务迁移。没有向原进程发新输入或帧额度。

CPU 合同覆盖真正的蒙皮消费者、初始化顺序、getter 无更新、配置 pause、同 tick
入离场和构造失败清理。局部 GPU 图应与原生姿态基线做逐字节回归并保存绝对 RGB
差异图；它不替代原版完整 GPU 帧对照。最终构建及测试状态以本轮审计 JSON 为准。

最终整合检查：23 项 GL3 回归、256 次有实际成员关联的进出场、待同步入场移除、
16 份原 DFF/32 次晚期失败及 Linux/WSL 菜单/新游戏 smoke 通过。真实 SceneObjects
局部图及五张其他原生回归图逐字节一致，各有 800×600 绝对 RGB 差异图。
Android x86_64 APK 编译通过，未安装/运行；Switch 30 个源文件的 31 条实际生产者
编译命令仅语法检查通过（共享变换文件有两个生产者），未构建 ELF/NRO。
详见 `scene-object-events-production-audit.json` 及同名源码快照。

证据根目录：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

## 启用章节前的剩余门槛

- 在正式 GameHost/新游戏装配中默认注入已验证的 ChapterSceneRenderer 资源工厂。
  该项现已在 AdvanceArenaLoad 装配，并验证原始新游戏至首句对白的宿主交接。
- GameWorldScenePass 的完整调度与 268/300/284 队列已接入章节，见
  [章节场景尾部](CHAPTER_SCENE_PASS.md)。+448 复用原序列 render；当前只在原文件
  确认缺失时使用禁用状态，实际存在的 sequence.xml 仍需装载/更新资源绑定。
- 复用 Machine 5/2/10、主角/NPC/怪物的共享任务与所有者规则。
- 将已验证的 SceneObjects 图形交接接到章节生命周期，连接其余实际游戏所有者，补齐
  环境/相机/未绑定角色的全局根顺序，退休全部旧 Frame/Engine/设备租约。
- 完整原版帧与第一章流程验收、ARM64 构建和现有真机验证。Apple 设备验证按用户
  选择暂缓。人工四元数历史 180/1800 分量分叉已由后续
  [正弦兼容边界](HANIM_REDUCED_SINE.md) 消除，完整章节验收仍待完成。
