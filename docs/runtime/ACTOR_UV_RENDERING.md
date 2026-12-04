# 角色基础 UV 矩阵的 librw 消费

## 分层及所有权

`DrawAppearance::uv` 继续只携带平台中立数值。角色绘制器允许有限的基础通道
仿射矩阵，拒绝非有限值及非单位第二通道；上层不包含 GL、EGL 或 librw 句柄。

矩阵通过 librw 公开 MatFX API 绑定到当前实际 material；现有 GL3 Skin
着色器读取 `UVTRANSFORM` 的 base matrix。Skin/HAnim、原顶点数据、光照、
材质颜色、深度及原 Atomic 提交顺序保持各自已有所有者。未变换材质直接使用
原始 UV，uniform registry 对相同值不重复上传；每帧不重建 UV 顶点缓冲。
这不是另写一套蒙皮或 UV 动画求值器。双层纹理／双层 UV 不在该路径内。

后端私有 `SkinUvScope` 使用公开 API 保存及恢复原 effect 和 base/dual 矩阵
操作数；临时矩阵仅在同步实际 draw 内有效。第一次给无 effect 材质绑定动画
可能分配 librw 拥有的 MatFX 存储，恢复 NOTHING 后按库契约保留至材质析构。
不直接改 plugin offset，不释放借用矩阵，不为每帧新建插件对象。
嵌套绑定和异常展开均恢复原操作数，其他未支持 effect 不被替换。

原生 DFF 的即时绘制、逐 Atomic 外观回调与延迟提交，以及显式展开 Actor
绘制均使用同一私有 scope。延迟任务冻结的是数值矩阵，不保存临时 MatFX
指针；即使调用方随后修改 UV，排队 draw 仍消费已冻结矩阵。

## 独立对照方法

`pal4_actor_uv_contract` 通过真实 ArenaSource/原 CPK 读取主角 101，导出原
DFF 及其展开 mesh 的 27,828 个 UV 操作数。五组矩阵覆盖单位、平移、缩放、
90 度旋转、skew，合计 139,140 次点变换。

Win32 `pal4-skin-uv-sdk-points` 在 SDK PC24 下调用匹配库的公开
`RwV3dTransformPoints`，独立生成期望 UV，不在测试内重写变换算法。
其结果烘入一份验证专用 DFF，再与原 DFF + GPU MatFX 矩阵进行图像比较。
两侧读取相同原始纹理和材料，但 UV 的产生路径不同。所有导出物仅供验证，
生产仍从原 CPK 内存成员读取，不依赖此工具或离线缓存。

五组即时、五组延迟图像均要求完整 RGBA 逐字节一致；延迟提交后故意将输入
UV 改回单位矩阵，检查任务确实冻结了数据。每组随后重绘无变换材质，要求
与初始帧逐字节一致。还验证 NaN、第二通道拒绝、嵌套 scope、异常恢复及
非 UV effect 保留。GL3 与 ES3 共用同一合同；Android 合同独立运行，
不需要重启当前应用或显示窗口。

证据位于：
`H:/PAL4/artifacts/librw-original-targets-20261107/actor-uv-work-20261109/`。
其中 `sdk-output.bin` 来自匹配 SDK；图像目录为每组保留并排图和绝对 RGB
差异图，不做遮罩、配准或阈值放宽。此前冻结姿态版本的三张角色图也保留
逐字节回归对照。最终运行和源码／二进制身份见该目录审计记录。

最终源码在 Linux OpenGL、Linux 原生 EGL ES3.0、Android 模拟器 ES3.0 三条
路径通过相同五组即时／延迟合同；共 30 对图像严格相同。另有 3 对修改前
冻结姿态图回归相同，均生成并排及绝对 RGB 差异。Android 独立合同运行前后
当前游戏 PID 未变。最终 APK 已实际安装并读回核验，不含原 DLL 或游戏资源；
正常新游戏观察首句后推进到第4句。同进程 EGL1→2 重建保持暂停玩法／NPC
状态及像素一致，真实单步通过。应用恢复另存一组截图并排和 RGB 差异。
这些结果不证明 Switch 驱动、原版整帧或完整章节验收。本轮没有生成 NRO。

## 尚未完成的生产工作

此结果证明角色基础 UV 矩阵的 GPU 消费，不是原 EXE 整帧截图通过，也不是
全部角色 UVA 动画已经接通。当前 actor UVA 的资源装载、原材质绑定列表、
`GameResourceManager::UpdateAndRenderClump` 中的实际更新时机、累计／循环
时钟、暂停与检查点还需按原版真实数据流接线。

`RequireStaticActorResources`、`ActorResourceFrame` 中对应保护保持，不能因为
绘制器支持矩阵就忽略 `.uva` 或捏造空列表。影子 BOX 扩展仍按独立提案确认。
主菜单／环境已有 UVA 路径继续使用 librw evaluator；详见
[UV 动画](UV_ANIMATION.md)。完整第一章、原版整帧及历史 117 像素门槛均未关闭。
