# 阴影 mask 所有者的组合恢复

后续：[binding 身份与根服务恢复](SHADOW_BINDING_CHECKPOINT.md) 已增加显式
恢复工厂；场景/章节和全局 Frame 的完整装配仍需完成。

2026-11-10。接续 [actor/light 共同恢复](SHADOW_ACTOR_CHECKPOINT.md) 与
[阴影相机检查点](SHADOW_CAMERA_CHECKPOINT.md)。本轮把真实 actor/light、两台相机
和已发布 mask 颜色图组合进 `ActorShadowMask` 的候选恢复流程。

## 颜色传输边界

`RenderTexturePixels` 是尺寸/格式/版本与从上到下排列的 RGBA 字节；游戏接口中
没有 GL、SDL、RenderWare 对象或 texture handle。`RenderTexture` 的可选
`CapturePixels/RestorePixels` 入口由 librw 实际颜色目标实现，其他后端默认拒绝。

实际 GL3/GLES 传输隔离在 `src/librw/texture_pixels.cpp`。纹理 facade 检查设备/
上下文与帧外条件，传输层保存/恢复 read/draw framebuffer、当前 texture binding、
pack/unpack buffer、alignment、row length、skip rows/pixels。临时 raw 绑定
不写 librw 的设备缓存，返回前恢复原 native 绑定。没有 camera begin/getLTM，
不会为取图同步 Frame 或改变相机数值。RGB8 输出 alpha 必须为 255；非法版本、
尺寸、长度、alpha 在 GPU 写入前拒绝。驱动错误会抛出，组合所有者只在未发布
候选上上传；不宣称 GPU 失效时对任意现存独立纹理提供事务回滚。

此接口只保存已知写入的颜色，不读取未初始化目标，也不保存深度。现有原游戏
mask pass 每次明确 CLEARIMAGE|CLEARZ，随后降采样和过滤写入临时目标；下一次
绘制不消费其旧内容。因此只需保存已发布的最终 primary/stereo 图，effects 和
其余 scratch 无需读回。冷/延迟分配状态完全不读取纹理像素。

## 所有者装配与生命周期

`ActorShadowMaskRuntimeState` 包含 sequence options、协调 actor/light 状态、
可选主/辅助相机状态、可选最终颜色及初始化/图像有效标志。Capture 要求健康、
帧外且无正在准备的几何，不推进动画或重画 mask。

Restore 检查版本/options 与 camera/image 生命周期是否一致，再构造未发布
`Impl`：恢复 actor/light、共享 geometry flags、两台实际相机，最后上传最终
图像。全部成功才交换 owner。校验/分配/上传失败销毁候选，旧 owner 保持可用。
source DFF、借用姿态身份与数值验证继续由已有组件处理，没有重写渲染算法。

恢复目标必须未绑定外部根服务且没有存活消费者，创建它的 backend 仍须存活。
已经调用 RootServices 的旧 owner 明确拒绝替换；应在新 owner 上恢复，再由
真实 binding 重新获取/安装服务。快照不复制回调闭包或假装旧资源地址继续有效。

## 实际验证

复用 SDL、HOST EGL、Android 原 CPK 资源诊断，四角色 101/103/106/105 各覆盖
32×32 过滤 mask 和 64×64 直接 mask：冷状态、延迟分配、已发布图像恢复及
移动根后的下一帧完整状态一致。七类非法快照拒绝且旧快照/Frame/Light 计数
不变；绑定外部根服务的替换同样拒绝。

EGL/Android 实际替换 context 并退休/重建 Engine，再恢复完整 mask owner，
已发布图和移动后的续行图均逐 RGBA 字节相同。颜色接口使用非整齐宽度的
7×5 RGB/RGBA 透明图，验证方向、alpha、非法数据、活动帧拒绝、非默认像素
缓冲/行距/独立 framebuffer 和 texture binding 保留，以及主相机状态不变。
既有 SDL/EGL render-texture/context-loss 回归和独立 CPU 公共头文件检查通过。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-mask-checkpoint-20261110/`。
当前执行为 `sdl-verified`、`egl-verified`、`android-verified`；精确图像并排、绝对 RGB
差异、SDK 数值复核、交叉语法检查和源码/二进制身份见其中最终审计报告。
早期 `*-first`/`*-final` 留作实现拆分和加强回滚检查前的证据，不替代最终二进制结果。

## 剩余工作

mask 组合恢复不等于原 GameResourceManager/binding/章节已完整交接。还需恢复
真实 binding 的调用身份和根服务、收集所有 shadow Frame，以及保存跨 owner
的全局 dirty-list 交错顺序；现有完整 Frame 和 ChapterHost 拒绝保护继续保留。
跨驱动与原版整帧门槛不因同后端恢复通过而关闭。第一章、Switch 真机和 Apple
验证仍开放；本轮未迁移 UI、未构建游戏 APK/ELF/NRO、未操作原版参考进程。

颜色读回仅由显式检查点调用；正常 Render/ProjectGround 没有新增逐帧读回开销。

最终图像审计：260 对同后端图像全部逐 RGBA 字节相同，其中 208 对为上一版
图像回归、48 对为四角色两种 mask 模式的恢复/续行、4 对为新 Engine/context
的完整 mask 恢复/续行。额外跨后端比较 16 对，SDL/EGL 8/8，SDL/Android 1/8
完全相同；其余失败保留。既有地面投影及原版整帧差异未关闭。SDK 相机每端
288×23 字、light 每端 288×34 字继续逐位一致。ARM64 五源、Switch 三源语法
检查通过，均未生成游戏安装包。
