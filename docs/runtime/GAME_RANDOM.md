# 游戏随机源契约

2026-11-04：用户选择“同一种子严格复现PC原版随机序列”。当前优先打通第一章主线。

## 当前已接入的独立随机流

| 使用边界 | 原版依据 | 便携实现 |
| --- | --- | --- |
| CRT15：巡逻、粒子及其他CRT调用者 | srand 73BB5E、rand 73BB68，共享8D12D0；初始值1 | GameplayCrtRandom；同一ChapterHost的所有相关调用者共用一个实例 |
| 战斗自定义MT | 现有RandomNumberGenerator，默认种子1105h、624字状态、69069播种、原版temper常数 | 复用已有实现，未替换为标准mt19937，也不与CRT15合并 |
| 效果范围随机 | 共享 EffectRandom，对应历史分析 63CCE0/63CDC0..63CE20；singleton 93CE14，独立32位状态 | EffectRangeRandom；ChapterHost 的 effect_range_random 供实际 EffectPlayback 消费，不使用 CRT15 或战斗MT |

2026-11-13 补充：上表不是全游戏随机调用者的完整清单。EffectRangeRandom 默认构造以自身 TimeSource（未配置时为公开 time()）播种；当前 ChapterHost 的 CRT TimeSource 构造参数只传入 crt_random，并不控制 effect_range_random。PC 观察器的 SeedEpoch 当前只控制已核验的粒子 Time 调用 644EC5 和四个 GOB timeGetTime 调用，不能据此声称效果范围随机或 Wobble 的 GetTickCount 也已对齐。后续若出现这些消费者的分叉，应先确认实际原版输入边界，再接同范围的受控输入，不能把三个随机流合并或强写输出。

本文下面的2026-11-04 IDA身份、测试和真机描述属于当日证据；当前活动 IDB 不一定与该原版 PE 相同，新的 hook 仍需实际目标字节核验。

本次IDA输入与用户原始PAL4.exe的SHA256一致：
`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`。
73BB68与VC6 SP5单线程LIBC.LIB的rand.obj完整.text段在重定位掩码后匹配，
两次_holdrand重定位均指向8D12D0；73BB5E的播种写入已单独核对原EXE字节。
不据此更改原有整个CRT排除清单，也不改PC native路径的公共host CRT选择。

## 实现与所有权

GameplayCrtRandom使用标准C++20的linear_congruential_engine，参数为uint32、
乘数214013、增量2531011、模2^32；返回原状态的第16..30位。
没有新增私有CRT类、堆或库内部实现。引擎隐藏在独立实现文件，头文件只暴露类型接口。
ParticleRandom接口从大型效果头文件拆为轻量头，避免随机模块依赖整个图形／XML层。

ChapterHost持有唯一crt_random；菜单与场景粒子借用它，MonsterMovementWorld的随机回调
也借用同一实例。换场景、重新开始新游戏不会擅自重置随机流；真实播种调用才改变种子。
清理时先销毁借用者，后销毁ChapterHost随机源。非空怪物场景仍有其他生产服务检查，
本接线不代表已经能入洞。

原粒子构造调用SeedRandom(CurrentTime())，仍保留原顺序。生产Time来自系统秒数，
测试可在构造随机源时注入同一时间源；移除了固定1234的预览时间与MT替代源。
严格对照除初始种子外，还需匹配后续重新播种的参数、时刻以及逐帧取数顺序。
本轮只证明随机序列与已绑定消费源，不宣称所有原版线程／系统的随机消费已经完全对齐。

## 诊断

Snapshot和WriteReport不取随机数、不播种、不查询时间。报告给出32位状态、最近种子、
播种次数、累计取数次数、最近播种后的取数次数与时间查询次数。
SetTracing可开启最多128条的内存环形记录，区分粒子／怪物／其他游戏调用位置，保留
before、after、value和序号；默认关闭，不逐次写盘。Switch完整status快照包含crt_random报告，
独立网络线程仍只读取主线程发布的不可变JSON，不能直接访问随机对象。

## 验证与范围

证据目录：`H:/PAL4/artifacts/switch-mainline-20261104/random/`。

- Win32测试在隔离进程中读取用户原EXE的两个已核对函数，仅重定位共享状态地址，
  执行原机器码。0、1、1234、1105h、32767、80000000h、FFFFFFFFh七个种子各比较10000次，
  返回值与完整32位状态全部一致；未播种的默认值也一致。
- Win32和Linux x64通过黄金序列、零种子、重新播种、跨消费者交错取数、时钟注入，
  以及有界记录不推进状态的测试。
- 已有战斗MT黄金序列与624项刷新边界回归通过。
- WSL Linux文件系统中的Switch完整ELF构建通过；缓存恢复后目标文件与重链接ELF哈希不变。
- ChapterHost随机绑定及原M01资源／门禁测试的结果见integration-result.log及验证清单。

本轮没有生成NRO或更新真机。导出的pal4_test-rng.elf是新中间产物，不能作为设备上
旧0.2.29 NRO的调试符号。主线仍需补齐怪物交互、场景控制状态及Combat生命周期。
