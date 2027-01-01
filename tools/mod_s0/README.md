# VK 版 MOD 系统 · S0 可行性验证

**决策（2026-12-26）：可以开始 S1.1 清单、能力表和函数目录。** 作者侧 TS + Wasm 可以只打一次包；双向内部 Hook 和小包整代切换可行。不同平台仍需分别构建**宿主**，不是让作者分别构建 MOD。现在不能承诺任意二进制可 Hook，不能把实验容器定为正式格式，也不能宣布移动端或主机的渲染方案通过。

对应[实施手册](../../docs/architecture/VK-MOD系统实施手册.md)。实验基于 VK 工作区 `4ced9e94f` 加本次测试改动，并非干净发布构建。只修改测试和独立工具；不修改战斗公式、游戏加载器、编辑器或玩家档，不依赖 RW 版 MOD。静态机位复用较早的专用实验构建，单独列证据。

## 实测结果

| 任务 | 可复查的结果 | 能证明什么、尚不能证明什么 |
| --- | --- | --- |
| S0.1 [M01 物理普攻](combat/README.md) | 同一夹具两次独立启动，与[留样](combat/m01.json)一致。实例 1 → 3，seed 1、mode 1，每击抽样 9 次，主伤害 −26.8768005、副伤害 0。普通 210 → 184，C2 挡伤 210 → 210。两者各 1 次攻击事件，受伤事件分别 1 / 0。 | 原版数据、生产公式与扣血路径。夹具禁止反伤，不证明反伤公式。去掉一次抽样、改 HP、改挡伤计算或多发事件均被拒。 |
| S0.1 [对白](../../game/tests/scripting/script_stack_tests.cpp)与编号档 | AngelScript 脚本栈连续两次在 giTalkWait 挂起，错误与重复回执被拒，进度只从 10 变为 17 一次。私有 0.dat 副本两次解析及往返后第三次解析完全一致。 | 原生脚本调度、模拟对白服务，不是 UI 播放。编号档由原有 C++ 读取器检查，不让 MOD 写 DAT。 |
| S0.1 [青鸾峰固定机位](scene/README.md) | 2026-12-14 专用 VK 构建、RTX 4080 SUPER / 610.88。两次 1920×1080 原图及各自恢复图三组对比均差 0 像素。 | 静态场景独立留样，不等于新编译的主干或动态游戏。 |
| S0.2 [无 JIT 双向 Hook](runtime/README.md) | 同一包在 Windows x64 与 Linux ARM64（WSL + QEMU）各跑两次。5 个私有目标、12 次事件、源码位置和结果一致；含直调、别名/函数指针、递归、捕获变量、异常恢复和停用。 | 依靠优化前编译插桩，不依赖导出全部函数。只验证选定形态的 After；不能从结果推出所有语言和签名均可拦截。 |
| S0.2 同进程换代 | 两端都在一个进程内 A → B → A，返回值 33/119 → 31/115 → 33/119。中途插入损坏 Wasm、初始化抛错、缺入口，均继续使用旧实例、旧计数。Windows 另做 5 轮 × 200 次激活，结果全部吻合。 | 单线程、同步安全点；不含游戏中的在途动作、跨代状态迁移、文件监视、MCP 或编辑器。 |
| S0.3 [现场编译](shader/README.md) | Windows 进程组合石面与雨水两段 GLSL，逐帧检查干燥、湿润、缓存、错误保持、编辑后更新，共 20,480 像素。另由 ARM64 模拟进程内的 glslang 生成 SPIR-V，经验证后在 Windows GPU 再核 4,096 像素。预期值加一时按预期报错。 | 无窗口 Vulkan 计算管线，非游戏图形管线。ARM 结果不是 ARM GPU 实测；未禁用主机网络或清理驱动缓存。 |
| S0.4 [插拔与另存](save/README.md) | 神剑花费 200 只在 A 层。带剑打赢普通 Boss，拔掉后保留原版 50 经验与 1000 钱，安全落点及原版领队可用。再战、另存、跨进程导入、重装，保留 65 经验、800 钱、一把剑和原药草；B 恢复到任务第 7 步，未知层原字节不变。发布前子进程退出、活动代损坏都读回旧代。 | 经济、扩展地点和战果是合成模型；真实 DAT 只原样携带并回读。没有实际断电、手机换机或游戏进程内存档写入。 |

两次不同目录打包（含离线 npm 重装）得到相同的 SHA-256。A、B 各 1,970 字节，使用 QuickJS 和 wasm3 解释执行。A：`121bd53100b1ca1a4b56e5dcccbb603b0cf66451e30abe26892432428de43dae`；B：`58fe49cdde6a64e532afb9cfd10a4b555983e328bfdec78a273bced8cf07e3c4`。

**耗时仅供选型，不设验收阈值。** 本机 Windows 五轮各 200 次预构建小包激活，取每轮墙钟时间中位数除以 200，约 **0.75 ms/次**。包含进程启动摊销、双 VM 新建、包自检、调用、释放与输出，不包含作者编译或游戏帧。RTX 4080 SUPER 的一次对照（湿润值 41）：进程启动到首张干燥图核对 296.15 ms，湿润源码编译 0.85 ms、至回读累计 18.66 ms，缓存命中编译 0 ms、至回读 0.64 ms，进程峰值工作集 118,128,640 字节。不是显存或设备性能承诺。

## 复跑

环境为 Windows 11 x64、VS 2022、Python 3.12+、Ninja、CMake、Vulkan SDK、WSL Ubuntu。所有依赖和输出都放树外。分别按下面三步准备一次；每条构建指令完成后再运行下一条。不要把私有存档、日志或游戏资源提交进仓库。

1. 从仓库根的 **VS x64 开发者 PowerShell** 构建现有的三个核心测试目标。按机器修改树外路径，确保 Ninja 可用。

```powershell
$lab = 'I:\PAL4\objs\mod-s0-lab'
New-Item -ItemType Directory -Path "$lab\temp" -Force | Out-Null
$env:TEMP = "$lab\temp"
$env:TMP = $env:TEMP
cmake -S game/core -B "$lab\core" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DPAL4_MODERN_GAMEPAD=OFF
cmake --build "$lab\core" -j6 --target pal4_portable_script_stack_tests pal4_combat_actor_start_contract pal4_game_save_snapshot_contract
```

2. 按 [runtime](runtime/README.md) 打包两版样例，并准备 `host-win`、`host-arm`；按 [shader](shader/README.md) 构建两个 Windows 目标及 `gl-arm`。Android 与 Switch 交叉构建不在综合脚本的必需项中。各子目录文档可能重新设置 `$lab`，下方显式重置到根。
3. 在仓库根运行 [run.py](run.py)。指定原版 gamedata 和已准备好的**私有编号档副本**，不自动查找玩家目录。用新目录保留每次回执：

```powershell
$lab = 'I:\PAL4\objs\mod-s0-lab'
$data = 'D:\Steam\steamapps\common\Chinese Paladin 4\gamedata'
$validator = 'H:\PAL4\builds\vulkan-sdk-1.4.363.0\Bin\spirv-val.exe'
$out = Join-Path $lab ("suite-" + [guid]::NewGuid().ToString('N'))
python -B tools/mod_s0/run.py --lab $lab --data $data --dat "$lab\private\save\0.dat" --validator $validator --output $out
if ($LASTEXITCODE) { throw "S0 failed: $out" }
Get-Content "$out\report.json" -Raw
```

综合脚本不启动游戏，不访问网络下载依赖。输出目录必须不存在，子步骤失败即停止，全部通过才生成根 `report.json`。`combat/` 对比向量，`dialogue.log` 记等待，`hooks/` 有按架构和代次的返回值，`gpu/` 有组合源码与编译记录，`layers/` 及 `original-*.log`、`returned.log` 保留私有编号档和前后快照。`wrong-level.stderr` 有意包含像素错误，不要将负例当成本轮失败。**Q01 单独按[场景流程](scene/README.md)运行**，不把过去的机位证据当作本轮复测。

## 仍需验证的风险

- Android arm64-v8a 运行时、Switch 运行时及 glslang 实验只交叉编译并链接到可执行文件/ELF；未安装到设备。iOS 未构建。Switch、iOS 仍需在设备本地断网、空应用缓存条件下验证新组合、首帧、内存峰值、缓存与错误恢复。
- S1 把实验的序号 ID 换成稳定的函数标识、绑定签名与版本；用正式清单、能力与锁文件做候选检验。不能直接将当前可信输入实验宿主用于第三方包。
- S2 再将真实普攻接到官方包，逐项对照 M01；S3 才能验收从改源码到游戏结果的完整热更新耗时；S4 再验证实际战果归属、关卡回退与断电持久性。
