# 阴影 BOX 查询：匹配 SDK 观察基线

2026-11-09 新增独立验证工具 `../ports/tools/bsp_source_probe/bbox_oracle.cpp`。
只调用匹配 Win32 SDK 的公开 API，不向移动运行时加入私有 BOX 算法，
不改变现有生产阴影拒绝门。生产兼容层扩展仍以
[限定提案](../history/android/RenderWare阴影盒查询兼容方案_20261107.md)的范围确认为准。

## 实际执行结果

| 原始 BSP | sector | 盒查询 | 最终三角形回调 | 空结果查询 |
| --- | ---: | ---: | ---: | ---: |
| Q01/Q01 | 84 | 150 | 77,363 | 56 |
| Q01/N01 | 12 | 32 | 16,373 | 7 |
| ZJM | 8 | 28 | 20,220 | 3 |

共 210 次查询、113,956 次回调。Q01 在第二个独立进程重跑，完整报告逐字节一致。
输入是此前已逐字节核验结构的原 CPK/BSP 导出物，生产不消费导出物。
工具直接检查回调顶点指针确属实际 sector 的索引三角形；审计检查命中 sector
属于候选、带树命中属于候选 entry map、range/map 长度及外部点空结果。

原 world/sector 左右顺序用于无指针身份，未按地址或输出重新排序。
报告完整记录 box、normal、point、vertices 的浮点位值和候选/回调顺序。
盒体 distance 按公开契约未定义，不读取它。候选树 iterator 以同一个 query box
分别作为 outer/inner 参数；这只是公开接口的独立观察，不表示已确认
WorldForAllIntersections 内部使用完全相同的裁剪参数。

证据目录：
`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-box-oracle-20261109/`。
`observation-audit.json` 记录数量、检查和未完成项；`source-manifest.json`
记录源码、原始输入、SDK库及验证二进制身份。

## 原版身份和验收边界

活动 IDA 的 `I:/Games/PAL4_game/launch.exe` 整体哈希不同于规范 PAL4.exe。
本轮逐字节核验原 `5FE040`（553 字节）与 `5FE270`（1051 字节）两完整函数体，
两份程序均完全相同，具体 SHA-256 见 `function-identity.json`。
此结论只覆盖这两段函数，不能推广到其他函数或整份 EXE。

最初观察轮没有执行原 EXE 的 BOX 查询，也未实现跨平台 BOX 查询；该轮 SDK 两次
报告一致不等于原版／跨平台等价。仍需受控重叠树与边界夹具、实际原阴影查询
盒体及原版回调输出、兼容层逐项对照，最后接未改写的共享
`CameraCollisionRender` 验证实际投影顶点、UV、颜色和 GPU 图像。
后续图像比较继续附并排图和绝对 RGB 差异图。

本轮未生成 APK/NRO、未改 UI、未提交代码。Apple 真机环境按用户回复延期；
Android/EGL 的已有验收记录保留，完整第一章和整帧等价门槛继续开放。

2026-11-09后续：上述210次查询的113,956条回调已作为诊断输入送入共享投影适配层，
SDK/Linux/Android共242批、214,977顶点的状态/UV/颜色/批次输出逐字节相同。该测试
只重放原SDK记录，不是便携BOX查询，也未启用GPU地面投影。
见[SHADOW_PROJECTION.md](SHADOW_PROJECTION.md)。

## 2026-11-09 限定兼容层与真实 owner 验证

用户已明确批准阴影必需的 BOX 扩展，授权与边界见上方提案，不再等待确认。
`rw_box_compat.h/.cpp` 和 `rw_box_triangle.cpp` 独立于图形 API：世界根入栈不加
world AABB 预拒绝，保持左右遍历、重叠/间隙边界、原 collision entry map、clip flags
及完整包含子树的连续 range 合并。缺失碰撞树的 sector 与原 7A4F90 一样跳过，
禁止线性扫描兜底。三角形判定保留原 outcode/边/对角线比较，并复用已验收数学边界。

- 三份原始 CPK：210 次查询、113,956 次回调，SDK/Linux/Android 完整一致。
  覆盖候选 sector、range/clip flags/map、最终回调顺序及 normal/point/vertices 浮点位。
- 受控三角形：16,056 例，3,844 命中，三端二进制报告逐字节一致。
- 受控 iterator：每端 1,533 次 collision 和 1,533 次 world 查询，SDK/Linux/Android
  完整文本行一致（仅平台换行规范化）。三轴、边界/点盒、重叠/间隙、独立 inner/outer、
  空/无分割树、非恒等 map、完整包含 range 和 32/64 深度均覆盖。
  SDK 分支只链接真实公开 iterator，不编入兼容实现。
- `SceneWorldRenderer::QueryShadowGround` 现连接 librw 场景 owner 保存的原始不可变
  BSP。LeasedSceneWorld 要求当前设备/活动帧；未迁移 UI，不使用 environment/floor DFF。
  相同 210 次查询在真实上传/绑定后再次通过，释放 factory/上传器后 owner 仍持有设备和
  源数据，异常同步传出，空 visitor/idle frame 被拒绝。
- CPU 负向测试覆盖提前取消、实际顶点指针身份、源不修改、异常后重试、无树不扫描、
  非有限/反向盒、坏 map、循环/超深树。畸形源拒绝是兼容层防御，未向 SDK 发送非法树。
- Switch 和 NDK ARM64 对 BOX 两源及真实场景/lease adapter 语法检查通过；不是设备验收。

证据：`H:/PAL4/artifacts/librw-original-targets-20261107/shadow-box-compat-20261109/`。
`world-binding-comparison.json`、`cross-platform-query-comparison.json`、
`triangle-comparison.json`、`*-iterators.txt` 及两个 syntax/audit.json 保留原始数据。
维护工具 `../ports/tools/bsp_source_probe/compare_bbox_reports.py` 比较完整 query 对象，
不排序、不忽略浮点位、不加容差；仅排除顶层生产者说明文字。

原 7A4310/7A4F90/7DAEF0 的活动 IDA 完整函数体已与规范 EXE 字节一致，见
`function-identity.json`。这仍不是原 EXE 同帧完整阴影行为或全游戏等价证明。
真实 BOX → 共享投影数值闭环现已通过（见下）；角色 mask 与真实场景 GPU 消费、
GameResourceManager/章节激活及原版整帧仍开放。此前 GPU/Android/历史 mask 差异不撤销。


同轮回归：SDL 与 Android 原 mask/ground owner 测试及异常/恢复路径均通过。
两端各 24 张 ground RGBA 与 BOX 接线前同端结果逐字节一致（不是跨后端或原版图像通过）；
比较目录 `shadow-regression-{sdl,android}-comparison/` 每例包含并排和绝对 RGB 差异图。
首次 Linux 未设置 offscreen 以及一次 Windows→WSL 输出路径拼接错误均为工具运行失败，
对应日志保留；修正运行参数后的三份完整查询通过，不作为算法修复记账。


## 真实 BOX → 共享投影数值闭环

`shadow_projection_contract` 新增可选 query catalog，提供每个输入所属的 WORLD/SCENE
及 SDK 使用的独立原 BSP 导出路径。保留原 210 个输入的矩阵、强度、mode 和盒体，
SDK 在真实 RpWorld 上调用 RpCollisionWorldForAllIntersections，Linux/Android 从原 CPK
加载原 BSP 并实际查询；记录文件中的旧 hit 数据不参与回调生成。两侧仍调用相同未改写
5FE040/5FE270 游戏逻辑，数学分别来自匹配 SDK 与已验收 librw 公开适配。

三端输出均为 242 批、214,977 顶点，17,120,878 字节报告完全相同，SHA-256：
`34155ac49f0b44f9ad50a3e0aca08d99ee35038071181bbd0e497c93445db81a`。
报告含原始顶点/UV/颜色位及状态/批次序列，且与此前 SDK 回调重放报告一致。
32 个受控用例仍为 37 批/27,087 顶点。证据 `actual-projection-comparison.json`、
`projection-query-catalog.txt` 和 `*-actual-projection.txt`。

此闭环的 sink 是数值记录器；不是实际场景 GPU、章节激活或原 EXE 同帧画面验收。
