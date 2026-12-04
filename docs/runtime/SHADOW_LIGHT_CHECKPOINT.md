# 阴影 light 组件检查点

后续：[actor/light 协调检查点](SHADOW_ACTOR_CHECKPOINT.md) 已补上父 actor 状态
恢复入口。下面的单独 light 父根前置条件继续有效；完整章节协调仍未完成。

2026-11-10。接续 [相机检查点](SHADOW_CAMERA_CHECKPOINT.md)。本组件保存实际 librw
方向光状态，不增加游戏光照算法，不改变原 `InitializeShadowLight` 或帧更新顺序。

`ShadowLightRuntimeState` 是无平台类型的数值状态：版本、父 actor 根状态、自有子
Frame 的 modelling/LTM/flags、radius/RGBA/minusCosAngle 六个 float 原始字及 light
标志。回调、parent/world/clump 链接、Engine/context 和 native 指针均归新资源。
Capture 不调用 getLTM 或更新层级；Restore 复用既有 ActorFrame codec，先验证所有
数值、标志宽度、方向光类型、自有父子关系及父根完全相同，再写入实际子 Frame/light。
失败不发布部分状态，不使用 setter 或改变全局脏根顺序。

LeasedShadowLight 在设备层统一拒绝活动帧和已失效上下文。资源退休后底层同样拒绝
捕获和恢复。旧适配器默认明确抛出不支持，不提供空快照或静默成功。

## 必须保留的所有权边界

父 actor 根必须由其真实所有者先恢复。重新挂接 light 会改变父根的脏状态：实际
资源重建测试先因 `parent not restored` 失败，随后作为应拒绝的回归保留，未修改
生产保护来迎合测试。light 不恢复父根、不保存它与其他 owner 的全局 dirty-list
交错顺序，也不恢复 actor、camera 或 mask 像素。actor 的活动 light 检查点拒绝
仍然存在；完整章节/Engine 恢复没有因此接通。

## 验证入口

复用现有 `shadow_resource_contract.h` 及 SDL、HOST EGL、Android 的资源诊断目标，
四份真实 CPK 角色为 101/103/106/105。每个角色覆盖冷捕获不触发同步、六个损坏
状态拒绝、重建后父根不匹配拒绝、活动帧捕获/恢复拒绝及资源退休拒绝。
101 的 96×3 输入在每次原 light 更新后扰动真实子 Frame/颜色，恢复后检查完整
状态及真实 CameraInput 消费结果，再与当前同输入匹配 SDK 的 288×34 字比较。
继续运行既有原相机、遮罩、降采样/过滤、owner 和投影资源链。

HOST EGL/Android 额外在实际销毁/重建上下文后拒绝旧 light 捕获/恢复；全局 Frame
和章节完整恢复保护不放宽。编译与实际执行结果、图像并排/绝对 RGB 差异及源文件
身份保存在 `H:/PAL4/artifacts/librw-original-targets-20261107/shadow-light-checkpoint-20261110/`。
具体通过范围以其中 `final-audit.json` 为准；诊断构建不等于完整游戏或真机验收。

本轮不迁移 UI、不构建游戏 APK/ELF/NRO，不推进或修改原版参考进程。
下一步是 actor/light 的共同资源构造与全局 Frame 协调，不能通过单独清除 light
标志、重放父 transform 或忽略额外 Frame 计数来绕过该门槛。

## 实际结果

SDL/llvmpipe、HOST EGL/llvmpipe、Android 模拟器 SwiftShader 均完成四角色资源链，
并各以 288 条、9,792 个数值字匹配本轮重新编译的 SDK oracle。扰动恢复后的实际
CameraInput 也一致。EGL/Android 实际 context 替换后的旧对象拒绝及 Engine 退休
检查通过。Android 连接中断后确认原模拟器进程已不存在，重新启动原 Linux AVD，
无窗口、无音频、800×600，boot_completed=1 后完成诊断；未重装游戏或资源。

Android ARM64 四份源码及 Switch 两份生产源码语法检查通过；公开头文件独立
CPU 构建/执行通过。图像结果和跨驱动未通过项保留在 `image-comparison.json`，
不以 light 数值相同替代原版整帧或 Android 像素验收。

图像最终结果：同一 SDL 后端增加 light 重建/拒绝测试前后 60/60 张 RGBA 完全
相同；SDL/EGL 为 54/60，其中全部 48 张非地面投影图相同，6 张地面投影图仍有
差异；SDL/Android 为 10/60。跨驱动图像门槛仍未通过。最初报告器对整个 SDL/EGL
资源链断言全同而失败，已保留数值结果和全部差异图；最终仅对同后端回归与明确
相同的非地面图作断言，完整跨后端通过要求没有被取消。
