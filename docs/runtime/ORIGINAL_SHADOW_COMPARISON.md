# 原版阴影中间阶段对照（2026-11-07）

当前结果：DFF actor 三角形读取漏交换前两个顶点的问题已修复，同一原版输入下
六张阴影阶段 RGB 全同，使用正常移植侧采样，未注入原版骨骼矩阵或遮罩。
下文保留修复前的定位证据；完整整帧、生产阴影 owner 和第一章仍未验收，
没有新增 BOX 查询算法，也没有构建 Switch NRO。
Apple 环境按用户安排延期，后续验证继续使用现有设备。

## 原版来源与持帧

原始 EXE SHA256 为
`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`。
在私有游戏目录启动，新游戏逐句核对并确认开场 25 个对白，关闭实际教程后，
请求 2 建立青鸾峰持帧，请求 3 仅授予 1 个完整帧。观测 DLL 保留最小游戏钩子，
排除相机解锁和菜单品牌增强；六处原始字节审计通过。不是无插桩原版。
窗口在副屏，以 800×600 窗口化运行；仅静音该进程的音频会话。

`export_shadow_fixture.py` 读取实际 Actor 的嵌入 CameraRenderState 相机、RwFrame
LTM、主角色根矩阵和 C01 时间字位。重复读取检查输入稳定，保留原始 RW 的标志
字，只有交给平台中立矩阵时转换成仿射 padding。没有反算或拟合相机。
C01 当前时间字位 `0x3c8b4396`；6515 个动画帧的载荷与原 CPK 成员逐字节一致，
排除运行时重定位的 prev 指针。重放仍使用移植侧动画采样，并未声称原蒙皮矩阵
已全量逐位通过。

实际原版帧共 815 次 draw；离屏捕获包括：

| 阶段 | Draw 范围 | 尺寸 |
| --- | --- | --- |
| 角色遮罩及反色 | 0–41 | 64×64 |
| 降采样 | 42 | 32×32 |
| 滤波第 1–4 次提交 | 43、44、45、46 | 32×32 |

所有目标读取、原目标切换 HRESULT 均成功，未溢出。仅保留 CPU 图片；临时
COM 资源在返回真实游戏调用前释放。插桩仅用于显式诊断帧，不能用来测正常帧率。

## 修复前对照和首处分叉

使用原相机、角色矩阵、C01 时间，从原 CPK 读取 101 主模型和 shadow 模型，
通过 librw GL3 实际 GPU 重放。图片均为原尺寸、无配准，逐阶段附带并排图和
绝对 RGB 差异图，未通过调整阈值或修改图片制造一致。

| 阶段 | 不同像素 | RGB 平均绝对误差（0–255） | 最大通道误差 |
| --- | ---: | ---: | ---: |
| 初始遮罩 | 14 / 4096 | 0.5400390625 | 255 |
| 降采样 | 12 / 1024 | 0.517578125 | 64 |
| 滤波 1 | 29 / 1024 | 0.4775390625 | 35 |
| 滤波 2 | 45 / 1024 | 0.4091796875 | 26 |
| 滤波 3 | 65 / 1024 | 0.361328125 | 20 |
| 滤波 4 | 76 / 1024 | 0.3173828125 | 16 |

隔离实验将实际原版 64×64 遮罩上传为后续 GPU 阶段输入，降采样和 4 次滤波的
输出均与原版 RGB 完全一致。输入遮罩本身的相等是实验设置，不能计作移植遮罩
通过；五个下游输出的相等说明本输入下纹理处理阶段一致。没有扩大成所有输入
或所有设备结论。首处真实差异仍在角色剪影生成，应继续核查原姿态/蒙皮输入与
栅格边缘，不能以最终滤波误差较小认定通过。

## 可复测工具与证据

- 原版观测：[original_observation](../../tools/portable/original_observation/README.md)。
- 观测器自身的实际 HAL 验证：[d3d9_target_probe](../../tools/portable/d3d9_target_probe/README.md)。
- 原版夹具导出：`tools/portable/original_observation/export_shadow_fixture.py`。
- GPU 重放目标：`pal4_librw_original_shadow_probe`，参数为原 gamedata、
  `fixture-words.txt`、新输出目录；可选第四个参数为原版 top-down RGB 遮罩，
  仅用于下游隔离实验。O2/符号、j6，GPU 测试串行。
- 比较工具：`tools/portable/librw_gl3_probe/compare_original_shadow.py`。
- 总证据目录：`H:/PAL4/artifacts/librw-original-targets-20261107/`。
- `probe-final/verification.json`：观测开关、状态/钩子恢复、Reset、像素方向。
- `original/`：原版截帧、侧图、审计、重放日志、帧额度、相机及动画快照。
- `fixture/`：可复用导出器输出，与首次实际重放输入的字节完全相同。
- `comparison-final/comparison.json`：真实剪影差异，不通过逐像素验收。
- `comparison-seeded/comparison.json`：原版遮罩输入的下游阶段隔离结果。

原版当前保留在 held 请求 3；后续操作必须先检查该受控进程是否仍存活，不沿用
历史 PID 推断状态。没有待完成的截帧请求，不得为观测超时盲目重发游戏输入。

## 骨骼与实际 GPU 输入隔离（2026-11-07 后续）

重新确认受控原版进程仍存活后，请求 4 使用零帧额度读取状态：实际仍为 held、
active_request=3、completed=granted=1，没有推进游戏。进一步读取同一原版
HAnimHierarchy 的 133 个 LOCALSPACEMATRICES 节点，节点与矩阵数组重复读取不变；
实际 shadow 的全部 40 个 Atomic 都借用该主角色 hierarchy。shadow 根矩阵的
12 个数值分量与主角色根矩阵相同。

加入三种诊断输入，生产运行时动画路径尚未替换：

| 输入模式 | 133 节点逐位相同数 | 不同数值分量 | 最大分量绝对误差 |
| --- | ---: | ---: | ---: |
| 当前共享手写采样 | 1 | 1580 | 0.0045740604400634766 |
| librw 原生 ANM/HAnim 采样 | 1 | 1577 | 0.04128456115722656 |
| 实际原版节点矩阵直接提交，仅诊断 | 133 | 0 | 0 |

librw 模式通过公开 Animation::streamRead、AnimInterpolator 与 HAnimHierarchy
接口读取 CPK 原 ANM；本次拓扑来自原版观测夹具，不能视作生产加载已接通。
未复制 SDK 私有动画算法，也未因库接口可用就替换生产代码：此样本尚不能支持
原生 HAnim 在原版数值门槛下直接替换当前采样器。

三种模式生成的六张 RGBA 图逐字节相同，初始遮罩仍有相同的 14 个差异像素。
这证明原版骨骼矩阵直送没有消除本次图像分叉；不能把手写动画的数值误差认定为
这 14 像素的已证实原因，也不能由一个 64×64 样本推断动画差异永远不可见。

`original_shadow_render_trace.h` 在实际 skin draw 结束、反色四边形开始前，通过
只读 GL 查询保存实际 program、world/view/projection、材质/环境及可读取的骨骼
uniform。调用完整转发实际 ActorRenderer，不替换着色器或绘制。加入该观测后的
六张输出与此前无该观测的输出逐字节一致。当前仅取得实际状态快照；尚未完成
跨 API 材质、权重、纹理与每个 draw 的全量对应验证。

后续入口：

- `export_shadow_fixture.py` 现在同时输出 `hanim.json`、`hanim-topology.txt` 和
  `hanim-matrix-words.txt`；读原进程数据，不依赖 Python 生成运行时资产缓存。
- `pal4_librw_original_shadow_probe` 可选参数依次为遮罩或 `-`、拓扑或 `-`、
  实际节点矩阵。相关模式写入 replay.json；原版矩阵直送只作诊断，不进入游戏。
- `compare_hanim_pose.py` 按原节点顺序比较 12 个数值字位，排除 RW 标志/padding；
  三项回归验证 padding、真实 1 ULP 分叉、拒绝混用世界坐标矩阵。
- `fixture-hanim/` 保存本次可复测夹具。
- `portable-default-final/`、`portable-librw-final/`、`portable-observed-final/`、
  `portable-seeded-final/` 为同一最终二进制的四次串行 GPU 运行。
- `pose-isolation-audit.json` 为骨骼、图像及观测器不改像素的汇总。

上述姿态隔离阶段新增的 C++ 代码属于独立诊断目标；后续正式资源修复见下节。
共享上层没有加入 GL 或 Windows 接口，没有修改 UI 分支或构建 Switch 应用。

## 原始三角形流解码修复与复测

进一步的无半像素修正实验使初始遮罩差异由 14 增至 33 像素，没有据此改变生产
采样约定。实际原版 shader 经公开 D3DX 反汇编确认，保持原矩阵与输入。
随后检查 DFF 三角形记录和原 BinMesh，发现全部有向三角形朝向相反。

活动 IDB 的输入 SHA256 与原始 EXE 相同。原 `Geometry_StreamRead 788840` 中
`788A09..788A23` 先交换半字 0/1，再交换 2/3；librw Geometry::streamRead 同样
从第一字高半部读取 v0，低半部读取 v1。已有 actor 解码器漏掉第一步。
这是既有资源格式边界的修复，没有重写 SDK 私有加载算法或修改剔除规则。
指令字节及所有权记录见本轮 `original-triangle-decode-ida.json` 和原库归属清单。

修复原始 CPK actor 解码、法线审计与开发用 Python DFF 读取器，加入 actor/
environment 共用同一序列化三角形的回归。保留碰撞输出及规范查询数据的现有顺序。
旧双端离线缓存自身的一致不能覆盖此原版指令；未重生成游戏运行时缓存。

结果：

- `comparison-winding-fixed/comparison.json`：初始遮罩、降采样和 4 次滤波均 RGB
  全同；original_mask_seed=false、observed_hanim_matrices=false。
- `main-dff-winding-verified.json`、`shadow-dff-winding-verified.json`：原 101 主模型
  131 和 shadow 40 个 geometry 的有向三角形、材质、重复次数与 BinMesh 一致；
  双方都排除不可绘制的退化三角形，没有扩大到所有 DFF。
- `q01-winding-comparison/comparison.json`：固定实际原版 Q01 整帧的 RGB MAE 从
  1.6097159722222223 降为 1.607648611111111，整帧仍未通过。
- `winding-validation/`：其余既有回归通过；actor 法线审计最初因重复旧解码顺序
  失败，按原指令修正后 `actor-winding-final.log` 通过，不放宽浮点断言。
- `linux-winding-smoke/`：实际 Linux 主菜单和新游戏冒烟通过。
- `android-winding-audit.json`：无游戏资产 x86_64 APK 安装/读回哈希一致，无
  Windows 二进制，保留 librw 许可证。
- `android-winding-context/verification.json`：实际 Android 到达 Q01/N01，原 PID
  保留，EGL 代次 1→2，暂停剧情/角色等状态和像素全同，重建后单步恰好推进 1 帧。
- `arm64-winding-build.log`：NDK AArch64 共享 actor 库构建通过；不是 ARM64 手机
  GPU 验收或 Switch 应用构建。

完整回归汇总见 `winding-fix-audit.json`。旧 14 像素分叉与矩阵实验记录作为历史
保留，不能再描述为当前未修复问题。动画的逐位数值缺口依然存在，此次图像全同
不证明动画全范围等价，也不补足生产阴影 owner/地面投影、非空怪物玩法或第一章。
