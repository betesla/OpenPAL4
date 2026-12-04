# 阴影相机组件检查点

2026-11-10。接续 [阴影相机](SHADOW_CAMERA.md) 和
[全局 Frame 检查点](RENDER_FRAME_RUNTIME_STATE.md)。本轮只覆盖真实阴影主/辅助相机，
未启用章节完整恢复，未扩大已许可的数学、LINE 或 BOX 算法范围。

## 状态与所有权

`RenderCameraNumericState` 保存实际相机 Frame、clip/view/projection 及已经初始化的
frustum/device 数值缓存；主设备的 `RenderCameraRuntimeState` 在其上增加 pose、
fog、ambient、目标尺寸和当前所有者状态。数值与主设备装配分别验证，阴影相机
复用相同 codec，不伪造一份主设备雾状态，也不复制 native 指针、回调或 GPU handle。

`ShadowCameraRuntimeState` 保存两个实际相机、source modelling/world 矩阵、42 个
输入字、6 个 bounds 字、frustum 类型、初始化状态及两个自有脏根的相对顺序。
Capture 不调用 LTM getter 或触发同步。Restore 先完成数值、输入/矩阵一致性、
根顺序及上下文条件验证，再发布状态；不推进游戏时钟、重放更新或调用相机 setter。
损坏状态、活动帧和旧上下文对象明确拒绝，失败不改变相机或全局状态。

自有根的顺序不等于全局所有者交错顺序。light、借用的 shadow actor、mask 像素、
纹理资源和章节生命周期没有被此快照覆盖。完整 Frame 的资源完整性检查继续拒绝
未协调的活动阴影；不可因本组件通过就绕过该保护。

## 当前验证

诊断源码为 `../ports/tools/librw_gl3_probe/shadow_camera_checkpoint.cpp`，三个显式目标为
`pal4_shadow_camera_checkpoint`、`pal4_librw_host_shadow_camera_checkpoint` 和
`pal4_android_shadow_camera_checkpoint`。不随默认产品构建执行。

SDL/llvmpipe、HOST EGL/llvmpipe、Android 模拟器 SwiftShader 各通过：

- 96 组输入、每组 3 次更新的 288 条数值快照，扰动后恢复并续行完全一致。
- 与本轮匹配 SDK 的每条 23 个原始字相同，共 6,624 字/后端。
- 14 个损坏/活动帧/失效上下文拒绝案例，失败前后状态不变。
- 主相机完整 Frame/fog 恢复与损坏模式、近裁剪值拒绝。
- 相机及 Engine 重建前后实际降采样/过滤纹理逐 RGBA 字节相同。

HOST EGL 和 Android 额外真实销毁/重建 EGL context 后重测。三个后端合计 8 对
同后端 GPU 恢复图全同。Android 是实际模拟器执行，不是仅交叉编译。
ARM64 五源及 Switch 四生产源语法检查通过；未构建游戏 APK/ELF/NRO。
既有 texture contract、公开头文件及实际 CSB 的章节完整恢复拒绝保护回归通过。

## 保留的图像差异与历史基线

新诊断逐阶段保存源图、降采样和两轮过滤图。SDL 与 EGL 相同；Android 源图全部
16,384 字节相同，降采样首次出现通道差（Android 减 SDL 为 -1..0），两轮过滤后
为 -2..0。最终 32×32 图的 1,024 个 RGB 像素均存在差异，尚未确定具体驱动/着色器
原因。源上传和同后端恢复已通过不能代替跨后端像素验收。没有颜色补偿、容差、
遮罩、对齐或替换基线；每次比较附原尺寸并排图和绝对 RGB 差异图。

历史 20261107 SDK 快照与当前输入头文件身份不同，本轮直接比较曾失败 840 字，
失败和输入身份报告保留。新 SDK oracle 使用当前同一输入重新编译，输出到独立
`sdk-current.jsonl`；三个当前后端与这个新配对观察完全相同。未覆盖历史记录。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-camera-checkpoint-20261110/`。
当前输出为 `sdl-stages`、`egl-stages`、`android-stages`，详见 `final-audit.json`、
`stage-image-comparison.json`、`numeric-comparison.json` 和 `android-arm64-syntax-current.json`。
旧测试的 fog 调用时机错误及中间失败保留，不能作为当前成功结果。

下一步仍需协调 light/actor/texture 和全局 Frame 顺序，再做真实章节暂停/恢复；
原版整帧、第一章、Switch 真机和 Apple 验证不在本组件通过范围内。

后续 [light 组件检查点](SHADOW_LIGHT_CHECKPOINT.md) 已增加自有数值状态及父根
前置条件；全局所有权及章节恢复范围仍保持上述限制。
