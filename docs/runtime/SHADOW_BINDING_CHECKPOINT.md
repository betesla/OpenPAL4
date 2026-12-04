# 原资源 shadow binding 的恢复与身份重绑

后续：[场景 owner 与姿态接管](SCENE_SHADOW_ADOPTION.md) 已验证同一规范分配
和实际 main 姿态源身份；全场景/章节与全局 Frame 装配仍待完成。

2026-11-10。接续 [mask 组合恢复](SHADOW_MASK_CHECKPOINT.md)。本轮在实际
`ActorShadowBinding` 上增加帧外快照和恢复工厂，继续调用未改动的共享
`GameResourceFrameView::RenderCamera/UpdateAndRenderClump/RenderClump2`。
没有重新实现原启用、UV 更新、可见性或投影策略。

## 保存什么，谁恢复什么

`ActorShadowBindingRuntimeState` 保存 enabled 原始值、是否使用独立资源根、
完整 mask 状态和 `ActorShadowResourceConditions`：规范字段40..71的姿态/
包围体数值、mode、previous-visible、UV 时间系数，以及 loaded/schema/list
的存在性。main、shadow、light、world、UV schema/list 等
逻辑身份不进入快照；没有复制 SDK camera-pointer 字段或整个92字 manager。
其中 loaded 只表示原字段9的零/非零门控，不代表一个可重绑的 native 对象身份。

调用方必须先恢复实际 main/world/pose 所有者，以及目标规范资源的相同数值
条件；再提供新域的 main 身份与 `ActorShadowIdentities`。工厂逐项检查数值
条件，确认新资源的11..13未借出且 world 存活，再构建未发布的 mask 候选。
候选数值/图像全部恢复成功、binding 包装对象分配成功后，才写入11..13：
原 enabled 值和新 shadow/light 身份。失败销毁候选，不调用 Close 去改写
未发布的游戏字段。旧的公开构造路径仍在成功构造真实资源后发布零启用状态。

恢复不调用 Enable、RenderCamera、world Synchronize、姿态回调或 UV 回调。
之后的 Update/Render/Enable/Close 继续走原共享入口，不为恢复写另一套策略。

## 根服务的生命周期

若快照的 resource_root 为 true，恢复后的 binding 处于等待根服务重绑状态。
调用方通过新 binding 的 RootServices 获取新资源的实际 producer，再装配到
其 ActorResourcePose；此步骤不重放 transform/update_objects。重绑前拒绝
Image/Update/Render/Enable/再次捕获，拒绝不毒化该 owner；Close 仍可释放资源。
非 resource-root 路径直接恢复为从 main pose 借用根的原模式，不虚构 producer。

工厂不证明调用方提供的是相同已恢复 main/world：这仍须由上层完整资源协调器
验证。本层只验证它能直接负责的规范条件、mask 身份、资源和生命周期。
创建 backend 及规范资源存储仍须按既有所有权合同保持存活。

## 实际验证

复用原 CPK actor101、Q01真实 BSP 与已观察相机/姿态输入的 binding 诊断目标。
SDL/llvmpipe、EGL/llvmpipe、Android 模拟器 SwiftShader 各验证：

- 启用快照用新 main/loaded/shadow/light/world 身份恢复，重绑后状态完全相等。
  恢复没有姿态/UV回调；随后真实 Update 消费一次新姿态源，mask 与原 owner 相同。
- 禁用快照恢复没有 camera/image；禁用 Update 不调用姿态，正常 Enable 再次
  生成相同 mask，Close 归还新规范字段。未绑定独立根的路径也可直接恢复。
- 六类无效快照、实际第二张表面分配失败，目标规范字段、原 owner、真实全局
  dirty-list 顺序、Frame/Raster/Light 数量不变。活动帧捕获/恢复明确拒绝。
- UV 用例给恢复方配置新的 schema/list/cursor/material 身份，验证原共享更新
  的 advance→apply→mask-pose 顺序和 .5 时间系数。该 UV owner 为受控接口夹具，
  不据此宣称所有游戏 UVA 资产都已验收。
- 既有原启用/更新/真实投影/禁用/重启、两个真实 BSP 的 world handoff、持久
  场景资源 owner 的 entry/leave/根事件及生产者观察测试继续执行。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-binding-checkpoint-20261110/`。
当前结果为 `sdl-final`、`egl-final`、`android-final`。源码/二进制身份、平台
语法检查、实际章节拒绝保护以及原尺寸并排/绝对 RGB 差异见最终审计报告。
较早的 `*-first`/`*-verified` 不包含全部后续 UV/禁用分支验收。

## 仍未完成

SceneObjectResource/ChapterHost 尚未把该工厂装配到完整资源恢复；ActorResourcePose
采用新 shadow 根服务、全局 Frame 完整集合与跨 owner 的脏根交错顺序仍需接线。
没有放宽现有场景和章节的活动阴影恢复拒绝保护。本轮 binding 工厂在同 Engine
上验证新资源身份；mask 组件的新 Engine/context 证明仍见其独立文档，不能
合并两项局部证明来声称真实完整章节已经恢复成功。

测试保持800×600离屏静音，不操作原版参考进程。桌面当前使用 llvmpipe，历史
D3D12参考图保留并分别报告驱动身份，不替换历史基线。跨后端/原EXE整帧、第一章、
Switch 真机和 Apple 验证继续开放。未迁移 UI、未构建游戏 APK/ELF/NRO。

最终审计：15 对恢复/续行图、6 对既有 world handoff 图、42 对本轮较早相同
驱动回归图、16 张历史 Android 图全部逐 RGBA 字节相同，共79对。另保存32对
历史桌面 D3D12 对当前 llvmpipe 的差异（0/32完全相同）和8对当前跨后端比较
（4/8相同）。全部附原尺寸并排与绝对 RGB 差异，未替换或对齐历史参考。
ARM64 三源、Switch 一生产源语法检查及独立 CPU 公共头文件检查通过。
实际原 CSB ChapterHost 仍无修改地拒绝不完整恢复；该保护未被本工厂绕过。
