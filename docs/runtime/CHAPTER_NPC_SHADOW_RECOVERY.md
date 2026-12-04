# 默认章节NPC工厂与完整阴影Frame恢复

后续准备/提交协议已关闭本文早期分步恢复的NPC提前解冻缺口，见
[NPC_FRAME_TRANSACTION.md](NPC_FRAME_TRANSACTION.md)。以下14项检查与证据根保留为
工厂接线阶段记录；最新协调入口另有24项检查，整个ChapterHost其他域仍开放。

2026-11-10接续 [NPC批量检查点](NPC_SHADOW_BATCH_CHECKPOINT.md)。原来的章节物件快照
只保留主角色资源，恢复后丢失shadow源和UV缺省验证元数据，不能构造真实阴影owner。
现在CPU快照同时保留原始shadow Actor、原hook表及uv_absence_verified；它们均为
原CPK派生的CPU数据，不持有设备、Frame、world或GPU资源。

## 默认工厂与全局资源域

`NpcCompleteResourceRestoreFactory` 仅用于已恢复的真实arena actor。它校验原CPU
Actor身份、NPC名字/类型、原shadow存在性、UV策略、完整主角色检查点和已导入world
entry，再用实际canonical prefix、新调用者身份及真实主角色姿态源重建binding。
不重放Initialize、Enable、动画选择、位置或显隐事件。候选失败依旧归还新阴影身份，
保留导入入口；同一个工厂随原章节renderer退休而失效。

新增显式 `CaptureFrameRuntimeStateWithShadows` /
`RestoreFrameRuntimeStateWithShadows`。它按实际arena actor、player的稳定语义顺序
登记绑定的mask，操作期间强持有真实owner，复用backend既有完整Frame验证与发布。
未登记的额外Frame、未恢复的组件继续拒绝；旧普通接口仍拒绝活动阴影。
公共生产接口不暴露librw、GL、EGL或平台句柄。

## 实际验证

`../ports/tools/librw_gl3_probe/chapter_npc_shadow_recovery.h` 从原M01/1构造默认章节工厂、
5名实际NPC和3份shadow，使用原模式1。隐藏一名带shadow的NPC，另外两名保留相机。
场景含真实BSP、environment及章节队列，不用自建替代工厂完成恢复。

每端执行两轮：真实绘制/更新，保存object、完整Frame、CPU报告和mask，批量退休，
销毁renderer/backend并确认Engine Dead及零Frame。新backend恢复object域，再由
此工厂阶段先恢复原CPU NPC集合、最后恢复全局Frame；后续协调入口改为准备候选、
恢复全局Frame后才提交CPU。完整Frame、CPU状态、原
ActorPlayback身份、mask与后续实际画面全部精确比较。EGL/Android还在两轮间调用
Host.ReplaceContext，真正销毁并重建原生context；SDL使用新的offscreen backend。

每端14项拒绝检查覆盖：普通whole-resource保护、缺少shadow时提前恢复全局状态、
过期工厂、错误shadow存在性、错误主角色检查点、恢复重入和第二候选失败。失败后
恢复阶段的拒绝保持CPU冻结、canonical prefix及目的地完整Frame状态不变，可重试；
退休前的普通捕获拒绝不冻结游戏。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/chapter-npc-shadow-recovery-20261110/`。
最终执行为 `sdl-final`、`egl-final`、`android-final`；first只保留阶段证据。比较保持
原尺寸并排与绝对RGB差异，不遮罩、不对齐、不加容差、不替换基线。

## 剩余协调

本轮将object域、NPC组件和全局Frame按明确顺序恢复，尚未启用自动ChapterHost
恢复。后续NPC与Frame的提交已由准备句柄协调，正式host仍需canonical player、
SceneObjects、monster/effect/clock等所有者的统一准备/提交协议。原host
和普通whole-runtime保护保留，不把此诊断当作完整设备丢失恢复或第一章通过。

本轮不是原EXE同帧图像验收。既有跨后端整图差异及Q06/QN05蒙皮palette失败继续
开放。UI不迁移，不构建游戏安装包，不操作原版参考进程；Apple设备验证延期。

最终三端各两轮、每端14项拒绝检查通过。场景与mask恢复共18对RGBA逐字节相同；
普通NPC及默认shadow生命周期回归另4对相同，共22对必需图像通过。历史first的
12对恢复图保留为过程证据。额外跨后端12对只有4对相同，剩余差异保持FAIL，不能
把同端恢复通过推广为跨驱动/原版整帧通过。每个比较均附原尺寸并排和绝对RGB差异。

原CSB首场景host保护、普通NPC两次Engine恢复与真实J01等待任务、默认原阴影
生命周期及CPU公共头回归通过。NDK ARM64对生产/诊断两源、Switch对生产源语法
检查通过；没有游戏ELF/APK/NRO或UI迁移。本轮全部结果及源码/二进制身份以证据根
`final-audit.json`为准。


Q06 palette follow-up (2026-11-10): the original-shadow abort is resolved;
see [Q06_SKIN_WEIGHT_COUNT.md](Q06_SKIN_WEIGHT_COUNT.md). Historical and
cross-provider visual differences remain failed gates, separately from recovery.
