# 原 shadow actor 与 light 的协调检查点

后续：[mask 组合检查点](SHADOW_MASK_CHECKPOINT.md) 已组合 actor/light、相机与
已发布颜色；binding/global Frame/章节装配仍需完成。

2026-11-10。接续 [light 检查点](SHADOW_LIGHT_CHECKPOINT.md)。此前重新创建 light
会使父 actor 根变脏，单独恢复 light 因父状态不一致而拒绝。本轮增加显式资源
协调入口，使用真实 actor 所有者恢复父状态，不放宽 light 自身的父根验证。

## 接口与层次

`ActorRenderer::CaptureShadowRuntimeState(light)` 返回 `ShadowActorRuntimeState`：
原 DFF/层级身份、geometry flags、当前采样姿态、instance、原生 Frame/Atomic/
palette/回调状态、自有根顺序、light 状态，以及 main-pose 借用绑定的原 bind
矩阵身份。它不是主角动画播放器的副本，不包含 native 指针或渲染 API 类型。

捕获必须由同一设备上的真实 actor 与其实际 light 共同调用；同设备另一 actor
的 light 也会拒绝。底层以实际资源身份核验 light 的父根，不能凭一份数值快照
声称拥有 Frame。借用主姿态的 shadow DFF 使用本入口；普通 actor 独立快照继续
拒绝 borrowed shadow 和未协调的活动 light。

`RestoreShadowRuntimeState(source, state)` 构造未发布的 actor 候选，验证 DFF、
借用绑定、姿态和全部既有资源状态，创建候选的真实 light，再通过原 native
codec 恢复父根、原始/渲染 Frame、palette、Atomic 缓存和自有脏根顺序，最后
恢复 light 子帧。只有全部成功才替换原 actor，并返回属于新 actor 的 light。
设备 lease 包装器在发布前分配；发布后没有可能分配失败的包装步骤。

共享普通 actor 的 codec、校验和候选发布流程，没有再写一份 actor 状态算法。
未重放动画/transform/setter/getLTM，也不清除 lightOwned 来绕过保护。
仍须释放旧 light、动画/root producer、延迟绘制及 world association 后才能
替换其 actor。失败清理候选并保留旧资源及真实全局 dirty-list 顺序。

## 实际验证

SDL/llvmpipe、EGL/llvmpipe、Android 模拟器 SwiftShader 各自对原 CPK 的
101/103/106/105 验证：

- 冷/待同步状态和真实遮罩绘制后的状态在新 actor/light 上完整相等。
- 六类无效状态拒绝，旧独立 actor 完整快照、全局脏根顺序、Frame/Light 计数
  不变；另拒绝另一 actor 的真实 light。
- 重建后实际遮罩 RGBA 逐字节相同；真实 light CameraInput 续行一致。
- 既有四角色相机、过滤、owner 及投影资源链完成。

EGL/Android 还实际销毁/替换上下文、退休整个 Engine，再从纯数值快照重建
101 actor/light，完整状态和实际遮罩图完全相同。它们不是在原 context 中
只调用一次恢复函数。普通 actor 的九次新 Engine 动画续行/图像恢复回归，以及
实际原 CSB ChapterHost 对不完整恢复的无修改拒绝回归通过。公开头文件 CPU
独立编译/执行通过；Switch 四生产源、ARM64 六源仅作语法检查。

证据目录：`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-actor-checkpoint-20261110/`。
`final-audit.json` 固定源码/诊断二进制身份；`image-comparison.json` 包含原尺寸
并排与绝对 RGB 差异图。既有 light 288×34 字 SDK 对照继续检查，不替换历史输入。

## 完整恢复仍需完成的部分

本轮没有把 mask 纹理像素、shadow camera、原资源 binding、角色间全局 Frame
交错顺序与章节暂停共同装配。完整 Frame 收集器仍拒绝额外 light/camera 所有者，
实际 ChapterHost 的完整恢复拒绝保持。后续由 mask/binding 所有者组合这些组件，
再纳入全局 Frame 集合，不能据本层通过声称章节恢复已经完成。

同后端重建图一致不等于跨驱动或原版整帧通过。SDL/EGL 地面投影及 Android
像素差异仍是开放门槛。第一章、Switch 真机和 Apple 验证同样未完成。
本轮无 UI 迁移、无游戏 APK/ELF/NRO 构建，也未给原版参考进程输入或写内存。
