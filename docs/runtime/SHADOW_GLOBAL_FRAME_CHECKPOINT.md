# 阴影全局 Frame 检查点

2026-11-10：新增显式 `CaptureFrameRuntimeStateWithShadows` /
`RestoreFrameRuntimeStateWithShadows`。调用者列出实际 scene、普通 actor 和
`ActorShadowMask`，后端同步只读借用实际 actor/light/camera；公共接口不暴露
librw、GL 或平台句柄。旧接口不变，未登记的阴影仍使完整性检查失败。

## 状态与恢复

先恢复普通 actor 和各 mask 组件检查点，重取 RootServices，最后恢复全局顺序。
阴影保存 original/render 两根、实际 light 子 Frame，及已分配时的两相机根。
延迟相机没有占位对象，生命周期不同拒绝。light 子 Frame 不是独立队列根。
组件数值及局部顺序必须已经匹配，全局层只恢复跨 owner 交错顺序。

所有 Frame（含干净 Frame）按实际分配数核对。重复 owner、外部根、遗漏 mask、
错误 light/根数量、无效脏根身份均拒绝。普通 actor、阴影 actor、每对阴影相机
分别保持内部根顺序。验证及分配完成后才修改链表，失败不改变已协调 owner。
借用接口只在实际 owner 健康、空闲、完成重绑时有效，不延长资源寿命。

## 验证

诊断 `../ports/tools/librw_gl3_probe/shadow_global_frame_checkpoint.cpp` 使用原 CPK Q01
BSP、101/C01、两个实际 mask，800×600离屏静音运行：

- 冷阶段含未生成相机缓存和延迟相机；暖阶段渲染两 mask 后以
  mask1 → 主角 → mask0 的真实操作生成跨 owner 脏顺序。
- 源 Engine 完全销毁，目标反序创建 mask，恢复前实际组件顺序不同，恢复后
  完整状态和后续绘制状态精确相同；退休后实际 Frame 为零。
- SDL、EGL、Android 各两阶段、16项负向检查通过，包含干净未登记 Frame、
  阴影内部根反序。EGL/Android 真实销毁重建 native context。
- 三端恢复前后共六对 RGBA 字节完全相同，每对附原尺寸并排/绝对 RGB 差异图。
- 原 CSB 新游戏580步到首场景，实际主角/阴影/本体绘制回归通过；不完整
  ChapterHost 退休/恢复仍无修改地拒绝。ARM64和Switch各七份生产源语法通过。

证据：`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-global-frame-20261110/`。
最终输出为 `sdl-final`、`egl-final`、`android-final`，first 输出仅作过程证据。

## 保留的限制

本夹具跨后端整图仍失败：SDL/EGL 两阶段57,922/57,924个 RGB 像素不同；
SDL/Android 为426,628/426,613。无容差、遮罩、对齐或替换基线。此前单一
shadow adoption 夹具的 SDL/EGL 通过只适用于该夹具，不覆盖本结果。

显式接口及默认NPC工厂已接入ChapterSceneRenderer，见
[CHAPTER_NPC_SHADOW_RECOVERY.md](CHAPTER_NPC_SHADOW_RECOVERY.md)。SceneObjects、canonical
player及ChapterHost跨域事务仍待接通，保护未放宽。
NPC的CPU提交现已延迟至全局Frame成功恢复，见 [NPC_FRAME_TRANSACTION.md](NPC_FRAME_TRANSACTION.md)。
本项不代表完整设备恢复、原 EXE 同帧整图或第一章通过。Switch实机、Apple待验证。
未构建游戏安装包、未迁移UI、未推进或修改原版参考进程。
BOX授权及数值门槛见 [SHADOW_BOX_ORACLE.md](SHADOW_BOX_ORACLE.md)。
