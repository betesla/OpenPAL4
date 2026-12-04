# 战斗世界资源与场景事件

`CombatWorldScene`直接从原始`PALWorld/CombatWorld/<场景>.cpk`读取BSP、光照贴图、
纹理及存在的trans／clip／clipNA／sky层。发现water层时明确拒绝，水面所有者尚未移植。
不创建离线资源或磁盘缓存。

事件顺序与来源采用`WorldManagerEventSubscriptions::kBindings`：
`re_join_scene`、`re_leave_scene`、`me_join_scene`、`me_leave_scene`，均为mode3。
原版导出`launch.exe.c`的53F7E0／53F830和原生适配器
`native/renderware/combat_world_scene_events_native.cpp`提供行为证据。
共享`WorldManagerStageEvents`增加typed解析入口，原32位适配器也调用同一算法，
便携版不构造虚假的WorldManager内存镜像。

Player与Monster事件从共享`CombatActorRegistry`按实际角色种类解析当前子模型；真正没有子模型时跳过。
加入调用实际`ICombatSceneModel::EnterScene`，场景保存该子模型的稳定借用，
遍历时取得实际Actor／Playback／父身份与位置，不随Player当前模型指针改变而替换成员。
执行实际激活服务前先发布双向所有权，并将成员标记为待完成；若服务已经挂接队列后抛异常，
仍由该场景负责解除借用，不能把子模型直接归池。待完成成员会阻止渲染遍历，直到重试激活或显式解除。
离开只写`(0, FLT_MAX, 0)`，原始Y位值为`0x7f7fffff`，保留模型与成员；
下一次stage刷新先解除旧成员，再刷新模型和阵型位置，最后再次加入。

真正`Detach`或Refresh归池前，绑定必须解除场景成员。场景停用失败时保留绑定和成员，
供显式重试，不能把仍引用当前场景的子模型放回池。`Close`先逐个解除成员，再取消自己的订阅；
实际子模型和stage成员持有注册表租约，活动期间直接注销角色也会被拒绝。
Close不归还模型，仍由实际模型所有者负责后续Detach。依赖必须活到显式关闭完成，
析构不能完成清理时终止进程，避免吞掉异常后留下悬空借用。

`VisitModels`把真实绑定视图交给渲染调用者，在整个访问期间禁止事件、刷新、解绑和关闭。
直接调用模型`SetPosition`也必须通过场景的修改门禁；不能绕过事件接口在渲染中改位置。
它尚未接入游戏APK的GPU绘制循环；当前测试会采样实际Playback顶点，但不是画面验收。
`ICombatWorldModelServices`仍要求实际相机、阴影和手部激活／停用服务，
只有受控测试接收者，不能将这些回调计数当作完整52ADF0／52AE70实现。
Player的非空re_*事件已接入自有缓存与共享stage生命周期。Player和Monster的mode2列表
独立持有注册表租约；Player入场前校验真实mode3订阅，阵型位置只取Roster条目。
当前只激活一个实际Player模型，多缓存切换及实时换装尚未接通。
每个池子模型可以唯一持有手部等资源组件；归池先停用，驱逐先关闭，失败保留资源以便重试。
渲染遍历期间也拒绝直接挂入资源组件。组件接口已接通，实际手部所有者仍未实现。

## 验证

2026-11-05 wave12：两端新增Player入场／世界组合合同，连同模型池、装备、Monster世界、
Roster、stage、缓存、挂点、ChapterHost及配音回归共44项全部通过。
最终命令、退出码及二进制SHA256：`H:/PAL4/artifacts/android-mainline-wave12/final-results.json`。
Player组合覆盖真实单人阵型、受控双人实际Roster位置、订阅预检查、重复stage条目、
离场保留子模型、渲染期资源修改拒绝、资源停用／关闭失败保留与重试。
相机、阴影和装备资源组件仍使用受控接收者，本次未生成或安装APK／NRO。

Linux和Android x86_64原始M01合同通过，记录在
`H:/PAL4/artifacts/android-mainline-wave10/parent-results.json`：

- 原始世界资源、四项订阅、空子模型、错误角色类型；
- 真实CombatStageEntry刷新／stage事件／scene事件顺序，激活失败的部分状态与重试；
- 渲染遍历借用同一个Actor及Playback，拒绝遍历期间的成员变更；
- 离场位模式、保留成员和模型、刷新后恢复阵型；
- 停用失败保留资源，成功归池解除成员，关闭失败重试与完整注销。

共享32位事件适配器原有测试同时回归通过。测试没有推进暂停的PC原版或安卓游戏，
没有新的画面对照，也不代表第一章或完整战斗通过。
