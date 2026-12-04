# 已恢复场景 actor 的实际姿态与 shadow 接管

后续组合捕获、显式正常退休和prepared候选取消的实现与验收见
[SCENE_SHADOW_RETIREMENT.md](SCENE_SHADOW_RETIREMENT.md)。旧普通接口的阴影拒绝仍保留。

2026-11-10。接续 [binding 恢复](SHADOW_BINDING_CHECKPOINT.md)。本轮把恢复后的
binding 交给实际 `SceneObjectResource`，并接通原 `ActorResourcePose` 的独立根
服务；未启用不完整的 SceneObjects/ChapterHost 全场景恢复。

## 所有权与验证

`BindRestoredCanonicalActorResource` 接受真实 main renderer/world、同一份共享
92字规范存储、必须逐项相同的 main 检查点，以及新恢复的 shadow binding。
main 必须未入场；调用方已恢复规范游戏数值。本工厂不复制另一份 manager 或
回放初始化、动画选择、位置/旋转/入场事件。完成候选接管才将其标为可用，之后
由正常 EnterWorld 显式入场。

`AdoptActorResourceWithShadow` 验证 binding 借用的规范数组地址/长度，以及其
姿态源确实指向同一个 main renderer，再获取新 shadow 的实际根服务。
`ActorResourcePose::AdoptRestoredWithSecondary` 只接管已验证资源；无参数旧入口
继续拒绝带 shadow 的资源。后续 Position/Rotation/Update 完全复用已有共享
GameResourceManager/helper 与真实消费者，不增加一份移植专用变换算法。

`ActorShadowPoseSource` 现在封装回调与私有 main 身份标记。只有
MakeActorShadowPoseSource 从实际 main 借用的源带标记；它仍保留实际 main，
每次读取当前姿态，不缓存旧 span 或选择另一动画时钟。普通诊断回调可继续用于
binding 诊断，但不能在场景接管时伪装成已经验证的 main。替换回调会清除标记。
标记是运行时 CPU 所有权信息，不写入快照，不是 native 渲染 handle。

接管 owner 强持有原规范存储，销毁顺序先释放姿态/根消费者，再释放 binding，
最后才释放规范存储。工厂消费新 binding；候选失败会归还该 binding 新借出的
11..13字段，旧场景 owner 和已验证 main 数值保持不变。它不接受或替换旧的
活动 owner，也不承诺在消费新 binding 失败后保留该 binding 的所有权。

## 实际验证

原 CPK actor101、实际 Q01 BSP、原共享姿态/资源策略在 SDL/llvmpipe、HOST EGL/
llvmpipe、Android 模拟器 SwiftShader 上执行同一诊断：

- 原 main 与 shadow 完整快照恢复后，由真实场景 owner 接管，主/影数值及
  已发布图像完全一致；接管本身没有变换重放或隐式入场。
- 正常 EnterWorld/LeaveWorld 验证真实 membership；随后相同 Position、Rotation
  和资源更新输入，主 actor、shadow 完整状态、规范40..71数值和 mask 图均相同。
- 错误 main 的姿态源明确拒绝，候选 binding 归还新字段，原 owner/main 不变。
- 无 shadow 的普通 actor 采用同一工厂恢复通过；不匹配的 main 检查点拒绝。
- caller 释放规范存储引用后，owner 仍保留同一分配；owner 销毁后存储释放，
  不遗留 world membership。没有用第二份存储通过值相等掩盖地址域错误。
- `CaptureGraphicsState/CanRetireGraphics` 对活动 shadow 的原完整性保护继续
  拒绝。新增 CaptureShadowState 只报告独立 shadow 状态，不能冒充全局检查点。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/scene-shadow-adoption-20261110/`。
当前三端结果为 `sdl-final`、`egl-final`、`android-final`；详见 `final-audit.json`、
`scene-shadow-adoption.json` 与原尺寸并排/绝对 RGB 差异。较早 `sdl-first` 不包含
后续 main 身份标记和完整拒绝测试，不作为最终二进制验收。

## 剩余接线

本工厂发布的是已恢复、未入场的规范 actor。现有 prepared world-entry 恢复入口
也具备显式 shadow 接管能力。SceneNpcs已有显式组合批量快照/暂停/重绑/提交，见
[NPC_SHADOW_BATCH_CHECKPOINT.md](NPC_SHADOW_BATCH_CHECKPOINT.md)；默认NPC工厂后续接线见
[CHAPTER_NPC_SHADOW_RECOVERY.md](CHAPTER_NPC_SHADOW_RECOVERY.md)。SceneObjects与host
跨域事务仍开放。全局 Frame 集合及跨 owner dirty-list 顺序已有显式
接口与独立三端验证，见 [SHADOW_GLOBAL_FRAME_CHECKPOINT.md](SHADOW_GLOBAL_FRAME_CHECKPOINT.md)，
现已接入ChapterSceneRenderer显式入口，尚未启用自动host恢复。
因此全章节退休/恢复拒绝保持，不把 detached owner 验证当作完整场景恢复。

跨后端与原 EXE 同帧整图、第一章、Switch 真机和 Apple 验证仍开放。测试静音、
800×600离屏执行，不推进/修改原版参考进程。本轮未迁移 UI，未构建游戏安装包。

最终图像结果：三端接管/移动6对及上一版回归66对全部逐 RGBA 字节相同，均附
原尺寸并排和绝对 RGB 差异。额外 SDL/EGL 两对相同，SDL/Android 两对仍失败；
跨驱动与原版整帧门槛保持。ARM64五源、Switch三份生产源语法检查通过。
