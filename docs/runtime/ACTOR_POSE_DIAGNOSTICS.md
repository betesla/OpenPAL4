# 实际主角姿态与 GPU 绘制诊断

2026-11-08。用于追查小木屋第4句原版跪姿、Android站姿分叉。没有修改游戏动作、
时钟、矩阵结果或Shader公式；没有迁移UI。本工具的同步GPU读回会使诊断帧变慢，
不能把该帧送入性能门槛或以其耗时推算Switch帧率。

## 分层与调用

`actor_pose_report.h/.cpp` 仅输出平台中立 `ActorRuntimeState` 中已捕获的数值词，
不调用动画采样、不持有GPU/Frame对象，也不导入GL、SDL、EGL或RenderWare类型。
使用既有正式renderer检查点取得源数据。纯CPU公共头守护已包含该接口。

Android适配层的 `DEBUG_POSE` 在GL线程捕获当前受控主角，发布 `actor_pose`
诊断快照并保存 `files/actor-pose.json`。它还请求下一次实际场景绘制的单次观测：

- `files/actor-gpu-pose.jsonl`：请求标识、context、实际场景更新计数、每次主角
  绘制的Atomic序号、Skin/Object/Scene中实际存在的uniform block、骨骼缓冲数值词、
  顶点位置/权重/索引属性描述及每项前4个顶点的原始字节、实际world/view/proj uniform。
  末行是3D读回完成标记。不同资源不一定具有所有block或uniform。
- `files/actor-scene-before-ui-bottom-up.rgba`：实际场景绘制完成、平台UI合成前
  当前目标的原始RGBA。底向上，尺寸在GPU文件末行，不能按PNG解释。

GPU读取集中在Android适配器 `skin_draw_capture.h`，通过已有平台中立提交观察器
观察正式绘制。只映射读取缓冲并恢复通用绑定；仅显式请求时启用一帧，随后解绑。
普通帧不执行这些GPU映射/图像读回。已有请求未完成时拒绝另一个请求。
网络线程继续读取不可变快照，不遍历游戏或GPU对象。

此处CPU快照与下一次GPU帧相邻；显示截图又晚于GPU帧。它们不是自动同帧协议，
不能仅凭请求标识宣称玩法或全部动画状态一致。跨context应拒绝比较。
当前只接通Android命令；共享序列化代码的Switch实际编译器语法检查通过，
不代表Switch端已有该命令或已完成实机验收。本轮未构建Switch应用ELF/NRO。

## 使用与二进制传输

在能访问模拟器UDP诊断端点的环境运行，例如当前WSL转发环境：

```powershell
wsl -d Ubuntu --exec python3 /mnt/h/PAL4/pal4_rewrite_android/tools/portable/capture_android_actor_pose.py --adb /mnt/h/PAL4/Tools/android/sdk/platform-tools/adb.exe --serial 127.0.0.1:5561 --output /mnt/h/PAL4/artifacts/新的姿态目录
```

命令只发送一次，输出目录必须不存在。超时后检查同一进程、同一请求；
可用 `--resume-journal 已保存的command.json` 向另一个新输出目录续读，绝不重发。
完成后保存CPU/GPU数据、3D图像、显示截图、双图和逐通道绝对RGB差异图。
UI造成的预期差异仍完整保留，不用遮罩或配准制造相同。

**二进制必须使用ADB `exec-out`，不能用 `shell cat`。** 本次首次传输实际
1920000字节的RGBA时，shell将LF扩为CRLF，电脑收到1922958字节，导致条纹图。
该失败文件和图片保留，不算GPU故障证据。新工具严格检查RGBA长度及设备端SHA256，
不裁剪、不替换字节以“修复”图像；一字节变化与换行扩展的拒绝回归均通过。

## 历史验证结果（修复前）

下列站姿异常及未定位结论保留为修复前记录，已由后续GPU输出观察与生产修复
取代。最终APK、严格整数oracle、恢复测试及未关闭门槛见
[GLES Skin UBO向量表示修复](SKIN_UBO_VECTORS.md)。

证据根目录：
`H:/PAL4/artifacts/librw-original-targets-20261107/opening-pose-20261108/`。

`pal4_chapter_opening_pose` 从原CPK/CSB正式新游戏开始，经真实媒体完成令牌和
前三句已完成对白确认，停在第4句J08/HOLD。它在离屏800×600下实际执行章节准备及
绘制；对白布局只配置已核实的前四个单页字幕，不迁移/验证UI绘制。
桌面GL及借用GLES3两种宿主均完成。与原版实际暂停J08的插值时钟字
`1075692163`（约2.464997秒）相同，133节点共1596个矩阵数值词全部逐位一致；
正式producer缓存及126份完整Skin调色板相同。工具不向游戏回填参考矩阵。

对应证据为 `original-paused-pose.json`、`desktop-final/pose.json`、
`gles-final/pose.json`、`desktop-original-verdict.json`、`gles-original-verdict.json`。
原版内存重复读取相同，但外层循环未持帧，因此这里只证明该暂停姿态边界，
不等于原版整帧/阴影或完整第一章验收。

Android x86_64实际原生producer同为J08/HOLD，其时钟约2.449999秒。严格比较器
明确报告两端时钟不同，**不计算跨时钟的“原版相同”结论**；本机producer→Frame缓存→
126份Skin调色板内部严格一致。`compare_opening_pose.py` 验证一位差异、时钟不一致、
截断层级和陈旧调色板均不能产生通过结论；原矩阵元数据/标志与12项数值分开处理。

独立 `pal4_actor_gpu_pose` 只从同一CPK模型执行顶层J08 Select/Seek到Android的
实际时钟，没有使用捕获矩阵作为输入。它与Android当前133节点矩阵逐位相同；
126份实际Skin GPU缓冲共96768个词、每份前4个顶点的位置/权重/索引字节完全相同。
world uniform相同；该独立探针使用独立设置的诊断相机，view/proj不作为相同结论。
其图像不是原版同相机全帧基线，不能用于放宽现有图像门槛。

最终APK `android-scene/` 已安装并读回一致，包内只有Android `.so`，未包含Windows
DLL；真实进入第4句后捕获126次实际绘制，GL错误全部0。
`scene-verified/verification.json` 验证1920000字节RGBA与设备SHA256相同，
续读既有请求没有重发。`scene-verified/pair.png` 左UI之前、右最终显示，
`absolute-rgb-diff.png` 为绝对差异图。**UI之前已经是站姿**，所以这次不是只在
UI合成后出现的异常。首因仍未定位；尚未覆盖全部顶点/索引缓冲、实际顶点Shader输出
或SwiftShader/HAL全部状态，不能直接认定驱动错误或擅自替换Shader公式。

下一步应在保持现有缓存/上传证据的基础上观测实际顶点变换输出和完整顶点输入，
与同源独立绘制对照，沿第一个分叉修复。历史117像素门槛、相机数值分叉、生产阴影、
完整主线、ARM64/实机性能与Apple构建/设备验证均保持独立待验收。
