# 环境8449分类与固定队列绑定

2026-11-07，接续 [环境距离状态](ENVIRONMENT_DISTANCE.md)。UI未迁移。

## 原版行为与修复

原 `BindGameArenaRenderClumps` 在加载时先处理8449透明分类，再包裹8450距离回调。
`65FE40` 先检查原 Geometry 的全部 PRELIT 顶点，再遍历全部材质槽；不局限于实际
BinMesh使用的槽位/顶点。原 `65FD70` 仅在该加载阶段保存并替换 Atomic 回调。
后来发生距离淡出，不会因此新挂接8449入队回调。

原生环境先前只检查实际draw的材质，并在逐帧看见alpha<1时临时入队。这两点均已
撤回。新 `geometry_alpha` 是现有共享 `RwGeometryPlugin` 的只读、有界数据适配器，
直接调用原 `GetAtomicGeometryMaterial` / `CheckMaterialAlpha` / `ProcessMaterial`。
不另写一套分类算法，不引入librw/GL/平台依赖。材质槽按原顺序保留，包含别名与未用槽。

librw所有者通过公共 Geometry/Material 接口提供原顶点、全部材质和已准备的纹理
alpha事实，构建时固定是否挂接入队。`SceneRenderStats::alpha_queue_atomics` 明确
表示静态绑定数。逐帧混合仍由实际draw的顶点、纹理及当前材质颜色决定，不能把
整个Atomic的队列归属当作所有mesh的混合开关。sky/water没有8449绑定。

纹理事实沿用原CPK读取器的RGBA/BC元数据；BC2/BC3保留原压缩raster的alpha标志
策略，不能因基级内容全不透明就删掉原队列项。这里没有声称所有外部PNG调色板、
设备格式或任意资产均已与原版扫描过程等价；实际资源结果与受控分类合同分别记录。

## 验证证据

根目录：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

- `environment-alpha-ida.json`、`environment-alpha-exe-audit.json`：五个分类函数的
  IDA指令字节与指定原始PAL4.exe全同；改动复用既有游戏函数，没有新增库算法重写。
- `original/environment-alpha-held8.json`：原进程新零额度回执仍held，completed/
  granted保持1，未推进游戏。重复读取对象字节全同。
- `environment-alpha-original-bindings.json`：实际Q01 clip3646/clipNA100个Atomic
  全部挂接队列，water18/sky3全部未挂接，原版与librw数目一致。这是静态绑定，
  不代表该帧全部提交候选或其顺序已经验收。
- `environment-alpha-cpu.log`、`environment-alpha-cpu-dependencies.txt`：PRELIT开关、
  未用材质alpha、纹理真假/缺失、空源及重置通过；CPU模块无GL/SDL动态依赖。
- `environment-alpha-controlled/`：真实原生DFF/GPU受控合同，未用透明材质槽和
  未用透明顶点都会延后到队列flush；不透明源后来淡出仍立即绘制，颜色实际按
  半透明混合；显式无队列资源继续直接绘制；8类资源计数恢复。四组配对/相减图齐全。
- `environment-alpha-resources/`：六个场景10份原CPK环境Clump均有非背景像素，
  资源替换失败保持旧像素、renderer退场后延迟flush像素均完全一致，8类计数恢复。
  非Q01仍使用诊断相机，不作为各场景原版视角验收。20组配对/相减图齐全。
- `environment-alpha-production/`：同一冻结原版、相机/姿态；当前Q01整帧与上一
  检查点逐字节一致，RGB MAE仍0.3509784722（0–255），没有宣称本轮降低误差。
  该视角没有触发两个受控分支；原版配对图与无配准绝对RGB差异图齐全。
- `environment-alpha-regression/validation.json`：23项全部通过，实际章节三张GPU
  输出与启用当前分类的探针逐字节一致。
- `android-environment-alpha-package.json`：构建APK与模拟器安装读回哈希一致，
  不含游戏CPK/DFF/影片或Windows EXE/DLL，保留librw许可。实际主菜单新游戏经
  第一段影片自然播放855帧后进入Q01/N01；第二段影片按已观察状态跳过一次。
- `android-environment-alpha-context/verification.json`：同PID EGL1→2，暂停玩法
  状态与恢复像素全同，实际重建后的renderer单步通过；配对/相减图齐全。这是
  实际安卓生命周期验证，不是同原版固定视角的图像验收。
- `switch-environment-alpha-syntax/audit.json`：15个相关源纯语法检查通过，没有
  请求或生成应用ELF/NRO，不等同于Switch应用链接或真机GPU验证。

最终源码哈希与证据汇总为 `environment-alpha-integration-audit.json`。旧的
`environment-distance-integration-audit.json` 保留为上一检查点，不覆盖历史哈希。

## 仍待完成

同距队列顺序、每帧全部可见/入队候选、四个历史材质状态、arena sequence与角色
完整阶段、原地面阴影、动画、非空战斗及完整第一章仍开放。Apple验证按用户安排
延期，Switch应用编译仍遵守仅用户指定或第一章通过后执行的限制。

后续已修正环境球心分组、缩放半径及Frame类型输入，见
[ENVIRONMENT_BOUNDS.md](ENVIRONMENT_BOUNDS.md)。该输入核验没有代替上述完整队列验收。
