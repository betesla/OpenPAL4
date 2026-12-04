# 移动端网络性能调试

Android 与 Switch 的移植层使用同一个采集器。运行程序后，局域网电脑通过
UDP 36779 查询；Switch 原有的 UDP 36778 游戏调试命令保持兼容。
Android 需要应用的 INTERNET 权限，不需要 root。ADB forward 不转发 UDP；
请使用设备的局域网 IP。此接口是开发功能，只观察移植层，不改变原游戏逻辑。

0.2.27 增加完整运行边界、脚本栈和截帧校验，见
[开发调试台](../../tools/portable/pal4_dev_console/README.md#完整运行边界诊断027)。
`DIAG OPEN` / `DIAG READ` 可从独立网络线程读取不可变快照。
帧号继续推进时仍可能已经脚本失败，应同时读取 error 通道。

0.2.29的Switch STATUS新增`player_navigation`（四玩家位置、float32位值、朝向与活动标记）、
`controller`和`scene_ui_state`。完整不可变status快照还包含`game_camera`。
这些只读字段用于普通按键／摇杆输入的路线复现，不写入玩家坐标或剧情变量；网络超时不代表游戏已停止。

## 采集

### 细分渲染 CPU 耗时（默认关闭）

`--command "RENDER_DETAIL ON"` 开启固定类别的帧内累计计时；采集完成后用
`--command "RENDER_DETAIL OFF"` 关闭。需要包含该功能的新程序，旧程序不支持。
`aggregate.native.cull/material` 分别统计静态 DFF 的视锥判断、外观与材质准备；
`aggregate.pipeline.total` 统计 PAL4 Atomic 管线总时间，`vertex/uniforms/draw`
为其内部顶点输入、材质 uniform/纹理状态和 librw drawInst 调用耗时。
`aggregate.render_state` 统计绘制边界的 RenderStateScope 状态保存/恢复，
包含其现有的 librw 状态刷新。它来自多个调用边界，也可能嵌套，不应与其它项直接求和。
这些是 CPU 墙钟时间；不能把 drawInst 时间直接等同于 GPU 时间。

每种类别每帧仅占一个事件槽，即使有数千次调用也不逐对象扩张缓冲区。
`aggregate.*` 的 duration 是该帧分散调用的累加，start 仅是首次调用位置，
不能把它当作连续时间轴区间；total 包含内部类别，不能相加。
细分计时会增加时钟读取开销，必须另采关闭状态的相同场景作为开销对照。
本功能不改变绘制顺序、剔除、材质或游戏状态。

```powershell
python tools/portable/capture_frame_profile.py 192.168.1.4 --seconds 15 --output H:/PAL4/objs/switch-profile
python tools/portable/capture_frame_profile.py 192.168.1.4 --seconds 5 --draws --output H:/PAL4/objs/switch-draws
python tools/portable/capture_frame_profile.py 192.168.1.4 --command STATUS
python tools/portable/capture_frame_profile.py 192.168.1.4 --command STOP
python tools/portable/capture_frame_profile.py 192.168.1.4 --command START
```

`frames.json` 保存逐帧原始数据，`summary.json` 保存 CPU p50/p95/p99、丢帧区间与
事件溢出计数。将 `trace.json` 导入 Perfetto 或 Chrome tracing 查看分层时间轴。
比较同一场景、同一镜头、相同输入下的采集结果。对话开启和关闭各采集一份，
可以检查 CEGUI 提交、纹理/顶点上传、着色器编译等开销。

## 数据含义

- `cpu_ms` 是整个被测回调/循环的墙钟耗时，包含其内部等待，并非纯 CPU 占用率。
  Switch 包括 `present.swap`，Android JNI draw 不包括 GLSurfaceView 外部的 swap。
- `interval_ms` 是相邻渲染入口的时间差，可揭示 Android 回调外部的等待。
- `gpu_ms` 使用 EXT_disjoint_timer_query 异步获取，范围为本帧渲染提交；
  不调用 glFinish，不等待查询完成。负值表示不支持、尚未完成或 disjoint，
  不能把 CPU 提交时间当 GPU 时间。GPU 时间以计数器显示，未伪造 CPU/GPU 时钟对齐。
  Switch 视频播放不启用外层 GPU 查询，以免与 libmpv 内部的同类查询嵌套；CPU 的媒体阶段仍采集。
  该值测量 GPU 查询区间，CPU 在区间内停顿也可能拉长结果，不能仅凭它判定 GPU 算力瓶颈。
  `gpu_state` 区分 0=未启用或扩展不可用、1=查询尚未完成、2=有效、3=disjoint 无效、4=查询队列满。
- CPU 事件包括主循环推进、场景/环境/天空绘制、CEGUI、shader 编译、纹理与动态顶点
  上传、CPK 读取/解码/解密。事件是包含子事件的墙钟时间，不能直接相加。
- 绘制次数和三角形数来自接入的共享 GLES 与 CEGUI 渲染器；上传字节数是提交量，
  不是常驻显存用量；CPK 字节是成功读取的解码后字节量，不是物理 SD 总线读量。
  初始启动发生在第一个帧入口之前的工作不归入帧统计。
- 帧概要附带场景、内部渲染尺寸及场景 MSAA 实际值。`--draws` 额外读取逐次绘制的
  顶点范围、shader program 和两张纹理的 GL 对象 ID，以及种类（0=普通模型、
  1=特效、2=天空、3=CEGUI、4=屏幕叠色）。这些 ID 用于同次运行内关联，不是资产名或跨运行稳定 ID。

## 边界与开销

保留最近 120 个完整帧，每帧最多 512 个事件；超出会累加 `dropped_events`，
总绘制计数仍继续。帧记录固定容量，采集不逐帧写盘，不读取整块显存。
每帧最多 1024 条逐次绘制记录，溢出由 `draw_records_dropped` 标出；概要计数不截断。
网络线程只读取已经发布的快照，主线程卡顿时仍能查询上一完整帧及 `in_progress`。
`stage` 原子地报告当前最内层已标记阶段，例如 `cpk.lzo`、`ui.prepare`；
没有阶段标记时为空。新增 Scope 的标签必须是静态存储期的字符串，不能传入临时字符串。
若操作系统或整个进程停顿，网络线程也无法响应。

默认启用；STOP 关闭后续帧采集（正在进行的一帧会完成），START 恢复。
每次比较需要注意采集本身有少量计时/内存复制开销。可用 STOP 做开销对照。
本接口不是完整的 GPU 帧重放器，不提供驱动内部调度、着色器逐指令耗时、全显存或
所有第三方媒体库内部调用。需要这些信息时另用平台 GPU 工具；不可由当前统计推断。

## 协议 v1

每个请求/应答各一个 UDP 数据报，文本命令、JSON 应答。

| 命令 | 用途 |
| --- | --- |
| `STATUS` | 开关、最新/最旧帧 ID、正在处理帧 ID、容量 |
| `FRAME <id> <offset>` | 帧概要和从 offset 开始最多 16 个 CPU 事件；id=0 为最新帧 |
| `DRAWS <id> <offset>` | 同帧最多 32 条逐次绘制记录 |
| `START` / `STOP` | 开关采集 |

响应 `next=-1` 表示结束；否则用同一帧 ID 和 next 继续分页。
已被覆盖的帧返回 error，不会混用新帧。采集工具延后八帧读取，以等待异步 GPU 结果；
仍未完成的结果保留负值。网络超时会重试，采集中被覆盖的帧会明确记录缺口。
正常结束时补读尚未读出的最近帧；这些帧可能仍缺 GPU 结果，但不会仅因等待 GPU 而省略最近证据。
断线或手动中断采集仍保存已经完整读取的帧，并在 summary 的 `capture_error` 中记录原因。

## 验证

`pal4_frame_profile_contract` 验证嵌套、溢出、环形覆盖、分页、GPU 帧关联、
启停和网络线程并发读取所使用的快照接口。设备验证还需确认 UDP 可达、
驱动扩展支持情况，并对目标场景实际采集；宿主测试不能替代 Switch 真机性能结论。

`profile_server_tests.cpp` 在 POSIX 宿主上验证实际 UDP、端口占用和主帧未完成时的响应。
`profile_gpu_tests.cpp` 使用宿主 mock 验证队列满、可用性轮询、disjoint 和不支持扩展路径，
不代表真机 GPU 时间正确。`python tools/portable/test_capture_frame_profile.py`
验证电脑端分页、绘制记录与断线后保留数据。新功能的跨平台编译检查不生成 NRO/NSP。

### 2026-11-04 验证记录

- Windows 宿主的 frame_profile 与原 CPK package 两项 CTest 通过。
- POSIX 实际 UDP 测试通过，包括主帧尚未结束时查询 stage/上一完整帧。
- 电脑采集工具两项测试通过（分页/逐次绘制；断线保留已采集数据）。
- 实际 UDP 客户端到服务端采集测试通过，合成场景的逐帧 40 条事件、40 次绘制均读回核验；
  缺口如有发生会记录在 missing_ranges，不按完整采集宣称。
- GPU mock 测试通过：查询未完成不取结果、队列满跳过、disjoint、不支持扩展以及不启动计时路径。
- Switch 完整 pal4_test.elf 编译、链接通过（RelWithDebInfo，O2，LTO 关闭）。未生成 NRO/NSP。
- Android x86_64 的修改模块完成交叉编译；网络接口测试程序使用 NDK 27 独立编译、链接通过。
  完整 Android 本地库链接未完成：原 FreeType/FFmpeg 静态库和原构建缓存路径缺失。
  恢复了官方 FreeType VER-2-3-1 头文件来源，没有用替代字体或空实现绕过依赖。
- Switch 真机已确认 HOME 图标启动的是本次安装的 NRO，36779 接口正常。
  主菜单快照读回连续 12 帧，CPU 事件和逐次绘制分页完整，每帧 89 次绘制；
  12 帧 GPU 查询均有效，耗时范围 2.167–2.688 ms。已恢复连续采集。
- 持续全量导出绘制明细时发现无线读取跟不上出帧，120 帧历史会覆盖；
  这类缺口是导出覆盖，不应直接解释为游戏掉帧。固定帧快照可先 STOP、读取、再 START，
  操作期间游戏继续运行。独立验证数据保存于 H:/PAL4/artifacts/switch-network-profile-20261104/。
- 尚未完成 Android 真机采集、Switch 3D 场景性能归因和实际采集开销对照。
  这些结果不证明游戏画面或逻辑与原版完全一致。

### 0.2.23 对话卡顿修复

参见 ../ports/switch/DIALOGUE_STUTTER_20261104.md。Switch 的 status/performance JSON 每两秒仍更新，
文件写入改由有界后台任务执行，主线程生成快照并排队；生成快照仍可能很慢。`diagnostics_ms` 是包含序列化的排队阶段主线程耗时；
`PERF` 中 `diagnostics_async` 和 `diagnostics_write_failures` 报告后台写入是否启用以及失败次数。
重复的每两秒 runtime.log 状态行已移除，实际游戏事件日志仍保留。

### Q01 持续低帧率

参见 [Q01 调查记录](../history/switch/Q01_LOW_FPS_20261104.md)。旧版真机 120 帧中
game.advance 平均 48.138 ms。原始 Q01 CPK 宿主拆分定位到粒子内存适配的树查找热点，
优化后同输入特效更新从 7.777 降至 0.844 ms，120 帧输出散列一致。
修正 NRO 真机同一 Q01 第 21 句取得连续 60 帧，帧率约 17.1 → 46.4 FPS，
game.advance 平均 48.138 → 11.545 ms，绘制和三角形数量一致，计时事件无丢失。
新增 effects.advance / objects.advance / npcs.advance 和 particles.emit / simulate / stream 计时。
diagnostics.enqueue 旧版单次最高 52.798 ms，修正包仍出现 47.837 ms；序列化尖峰尚未解决。

Switch 的内联计时代码使用 TLS；`pal4_portable_profile` 将 libnx 所需的
`-ftls-model=local-exec` 作为 PUBLIC 编译要求传递给依赖者。
新增使用者必须链接该目标，不要只包含头文件或维护一份分散的编译选项目标清单。
0.2.23 第一份粒子优化 NRO 曾因新增使用者漏掉该要求在主菜单崩溃；
Build ID、故障指令与修正包身份见 Q01 调查记录。

### 2026-11-10 图形适配层边界

遗留 GLES GPU 查询实现已从 `pal4/portable/profile_gpu.h` 移至
`pal4/graphics/gles_profile_gpu.h`，命名空间为
`pal4::graphics::gles_profile`。Android JNI 与 Switch 平台入口直接使用该
适配器；游戏侧 `pal4/portable/frame_profile.h` 只保留帧记录、数值和查询协议，
不导入 EGL/GLES 类型。旧头文件已移除，仓库内调用者全部迁移；没有兼容别名
把原生实现重新导出到 portable 命名空间。计时算法和协议内容未变。

原 GLES 宿主 mock 通过队列满、结果可用性、disjoint、缺少扩展与停止采集测试。
无原生图形 include 目录的公开头文件目标通过，且以冲突声明禁止 portable
命名空间重新导出 GpuTimer/GpuScope。Android ARM64 实际 JNI 入口和 Switch
实际 main.cpp 均用目标原有编译参数通过语法检查；没有构建应用包。
可复用的显式测试目标为 GL3 probe 构建目录内的
`ninja pal4_gles_profile_tests`、`./pal4_gles_profile_tests`。
首次手工测试命令漏链接 frame_profile.cpp，修正链接后通过；该诊断链接错误
不代表产品运行失败。验证证据在
`H:/PAL4/artifacts/librw-original-targets-20261107/profile-layering-20261110`。

这是平台分层检查，不是画面或第一章验收。librw 桌面设备的独立异步查询见
[ASYNC_GPU_TIMING.md](ASYNC_GPU_TIMING.md)；其 GPU 样本也不替代原版画面对照。
