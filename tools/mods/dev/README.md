# S3 · 用文本、MCP 和真实 VK 预览迭代一次普攻

## P17 · 端到端复验

[已有工程首次构建就报错？使用 --repair-on-error 通过 MCP 查错、修复并显式启动首个预览](repair.md)。只对私有作者会话生效，默认仍在首次失败时退出。

[同一签名候选在暂停的 PC 热换、独立 PC 冷回放和 Android 实验模拟器冷回放间核对，失败回退](crosscheck.md)。默认禁用，不开放设备写接口。

## P7 · 普通作者工程

使用工作区根的 `profile.json`、各包的 `mod.json` 和源文件，见 [P7 手册](../ports/P7.md)。旧 S3 工程仍可运行。新流程：

1. `capabilities.inspect` 读取当前宿主实际能力；`scope.inspect` 读取本代订阅、已创建的作用域、序号及待处理票据数量。
2. `project.check` 校验、签名并产出候选 digest。传给 `reload.plan`，核对 hot、boundary、changed、removed 及结构差异；预检在运行时副本进行，不触发真机位或扣款。
3. `reload.apply` 同样先预检。写请求须携带现有会话标识、期望 revision 和 generation；若不能热切则只返回计划。允许热切时在动作边界发布，上一代的作用域不可继续使用。结构指纹是保守检查，不支持任意 ABI、Shader 和活跃脚本栈迁移。
4. `trace.explain` 传 key 查当前资源、事件或服务的声明、源码、选主与 Hook；`executed:false` 表示解析结果，不是调用证据。传 runId 查已有战斗回放。换代后重采可视帧，再确认原始输入、场景和收据。
5. `python -B tools/mods/dev/test_p7_live.py --root <新目录> --host <pal4_mod.exe> --bridge <pal4_combat_host.dll> --clang <clang.exe>` 运行真实桥接、MCP 分发和失败回归；它本身不启动图形窗口。

## S3 回归基线

可视化检查不再依赖固定帧号。参见 [同帧截图、HUD 安全区、相机和脚本等待](visual.md)：PC 编辑会话与独立已装签名组合、Android 私有预览（默认只读，可单独授权已签名后处理热更）、MCP 行为及真实对白面板/御剑验收。

**2026-12-26 本地验收。** Windows x64 Release，独立 PAL4 Editor `59bcf74`，MCP SDK stdio。三次新会话共六次 M01 同输入回放，首轮 PID 134960，运行 `88cea0ba15bf4a47b515f59bc907bf58` / `352abe8dea8e44509442726540cb45fd` 分别为第 512 / 1024 帧。第二次普攻是 2501→1001，9 个随机样本相符，原始幅值 21.519199，主伤害 -25.823040 / -32.2788，副伤和反伤均为 0，HP 197→172 / 165。单独受控探针才是 90→108 / 135→100，责任函数 `demo.cap/src/cap.ts:4`。更改未触发进程重启。编译错误 TS2322、重复请求、过期代次、旧帧、草稿冲突、真实脚本挂起、单步与进程故障恢复均通过，隐藏编辑器实点与无界面探针对齐。

| 路段（毫秒） | 冷：中位数 [最小, 最大] | 暖：中位数 [最小, 最大] |
|---|---:|---:|
| 保存→构建 | 5850 [3197, 6318] | 1712 [1711, 2150] |
| 构建→首次命中 | 13507 [11036, 13765] | 9605 [9454, 9928] |
| 发起回放→目标事件 | 10504 [10079, 12092] | 11382 [11285, 11958] |
| 事件→服务生成证据 | 244 [185, 329] | 1039 [353, 1455] |

每组仅 3 次，最近秩 P95 即最大值；时间段有重叠，不能相加。暖回放重新加载场景，不能解读成缓存一定使所有环节变快。

这是 Windows VK 开发入口，不是玩家默认开关。原版游戏数据和测试档不进仓库。沿用 [S2 的构建参数、M01/1 10600 档和环境](../combat/README.md)，分别构建新版 `pal4_mod.exe`、`pal4_combat_host.dll` 和 `pal4-windows-vulkan.exe`。MinGW 运行库要在 PATH，使用 `tools/mods/package-lock.json` 对应的 TypeScript 和 Node，设置 `NODE_PATH`；作者侧的 Clang 必须能输出 wasm32。开发会话另需 Python 3.11+、Pillow 和 Python MCP SDK 1.x。本轮使用 Python 3.14、Pillow 12.1.1、mcp 1.30.0。引擎、编辑器、存档和各轮回放均使用单独目录。

## 启动

原生 SDK 的目录检索、对象与函数元数据、TypeScript 类型、Hook 模板、MCP 单步签名热更及无窗口宿主演收见 [引擎 SDK 与热重载](engine_sdk.md)。常规预览可追加 `--surface <functions.json>`，不另开 MCP 服务。

**本机验收可选的单命令入口：** `python -B tools/mods/dev/studio.py <review.json>`。在[验收配置](../../../docs/architecture/VK-MOD开发版验收.md)基础上提供 `editor`（含编辑器和探针的目录）、`host`、`clang`，可选 `nodeModules` 和 `pythonModules`，均为本机绝对路径。它在 `sessions/editor/<唯一编号>` 建立独立开发密钥和工程，先启动预览，再将编辑器接到同一会话；终端打印这次会话的 `preview/mcp.toml` 和工程位置，**不**改写全局配置。关闭编辑器即结束预览。下次可以用 `--workspace <上次的作者副本>` 继续编辑，不要指向已安装包。加 `--check` 不手动打开编辑器，而是从生成的 TOML 建立真实 MCP 客户端，核对会话和工具集，再跑编辑器探针及 GUI 自动化。

```powershell
# $vk / $vm 分别是上述两个构建的可执行目录，$out 是树外私有目录。
$dev = (Resolve-Path tools/mods/dev).Path
$env:PAL4_MOD_SESSION = Join-Path $out ('session-' + [guid]::NewGuid().ToString('N'))
$key = Join-Path $out 'dev.pem'
if (-not (Test-Path $key)) { node tools/mods/sign.cjs keygen $key }
$common = @('--exe', "$vk\pal4-windows-vulkan.exe", '--host', "$vm\pal4_mod.exe",
            '--slot', $slot, '--data', $data, '--key', $key, '--clang', $clang)
python -B "$dev\session.py" --session $env:PAL4_MOD_SESSION @common --visible
```

`--visible` 可去掉，仍是真 Vulkan 渲染。每次启动枚举 3840×2160 显示器，复制单个档到空白私有目录，使用固定种子 1、真实路线输入、空音频后端。首个稳定边界自动暂停。`--workspace` 可复用另一个**作者副本**（会原地保存编辑）；默认种入三包。不要把已安装的包、仓库模板或玩家目录当工作副本。停止可在会话目录新建空文件 `stop`。服务不改全局 Codex 配置，不开放 TCP 端口；目录仅限可信的本地开发者。

在另一个终端使用相同的 `PAL4_MOD_SESSION` 绝对路径：

```powershell
python -B tools/mods/dev/protocol.py session.inspect
python -B tools/mods/dev/protocol.py registry.resolve
python -B tools/mods/dev/protocol.py trace.explain
# 复杂参数建议用 JSON 通过 stdin 传入
@{path='demo.power/mod.json'} | ConvertTo-Json -Compress | python -B tools/mods/dev/protocol.py project.read -
# 编辑器来自独立 PAL4 Editor 的 feature/vk-mod-s3；不设置该环境变量时无 VK 开发会话。
& "$editor\pal4_editor.exe" "--user-settings=$env:PAL4_MOD_SESSION\editor-settings.json"
```

Codex 本地 MCP 配置示例（替换为本机 Python、脚本和**本次会话**路径；仅示例，不自动写入）：

```toml
[mcp_servers.pal4_vk]
command = 'C:\Python314\python.exe'
args = ['-B', 'I:\worktree\tools\mods\dev\protocol.py', '--session', 'I:\private\session-001', 'mcp']
tool_timeout_sec = 180
```

## 调用和失败行为

- `session.inspect` 读活动锁、真实 PID、帧、脚本、测试档、工程修订及草稿。`session.select` 按路径、ID 或 GUID 选择资源。GUID 为该工作副本相对路径的稳定 UUID，改名视作新资源。编辑器的层级和 Inspector 共享该选择。`project.read/draft/discard` 处理磁盘与未保存缓冲。
- `registry.resolve` 以宿主实际装载锁核对候选目录，返回接口或函数、源码行、签名和 Hook 链。`trace.explain` 缺省用相同锁、独立 VM 的 90 探针；给 `runId` 则读实战指定动作。不要将探针冒充战斗证据。
- 所有写命令从上一回执带回 `expectedRevision` 与 `expectedGeneration`。给 `requestId` 即可重试同一请求；同 ID 改参数拒绝。服务串行处理，同一请求由 CLI、GUI、MCP 共用响应账本。外部改动和编辑器草稿冲突返回差异，不覆盖。`project.check` 的 `edits` 是相对路径到完整 UTF-8 文本的映射。先保存工作副本，后从内容快照构建，核对依赖、类型、签名、函数及排序；失败源码保留供修复，运行代不变。`runtime.apply` 只接收当次成功检查的摘要，须在动作边界；结构或有状态变化保守拒绝，不提供通用迁移器。等待脚本拒绝替换，可重读测试点。`runtime.restore` 恢复最后经执行验证的源码、包和测试点；进程已死才重新拉起，诊断不随进程丢失。
- `checkpoint.capture` 固定槽、输入文件摘要、种子、场景及稳定帧；不是任意内存快照。`replay.until` 的 `checkpointId` 加 `event= combat.physical:2` 取第二次普攻（也支持 :1）。在同一进程内重建场景、重新初始化 SDL/Vulkan 子系统，保留已装载的宿主，重新建立独立的执行及提交空间。`capture.diff` 比对 `before/after` 两个运行 ID；后者必须仍是当前暂停帧和代次。只有实际命中、提交、双方 HP、RNG、截图校验全部通过才记录执行证据。错误回执不填旧截图。`runtime.pause/step/resume` 支持单步或恢复指定 `frames` 后再暂停。
- 无 profile.json 时默认接入 S2 三包；自定义工程见上方 P7 手册。回放仍限定 M01 两条路线，不是通用任意场景调试器。服务关闭后重新开会话，旧账本仅用于查证。GPU 调度、墙钟、外部 I/O 不回滚；存档插拔另见 S4。

## 自动验收

```powershell
python -B tools/mods/dev/test_project.py
python -B tools/mods/dev/bridge_test.py --host "$vm\pal4_combat_host.dll" --root $s2Packages
python -B tools/mods/dev/verify.py @common --editor $editor --output "$out\acceptance" --rounds 3
```

`$editor` 包含独立编辑器的 `pal4_editor.exe` 和 `pal4_vk_session_probe.exe`，`$s2Packages` 是 S2 `prepare.py` 的输出。验收串行启动多个新服务，`acceptance.py` 只通过官方 MCP SDK 的 stdio 客户端读写文本和调试。故障夹具仅结束自己的私有子进程。每轮保存 `agent/transcript.jsonl`、`agent/result.json`、`runs/<runId>/evidence.json` 和 PNG；汇总 `timing-ms.json`。GUI 用真实隐藏窗口、Win32 点击、语义自动化与独立 C++ CLI 对照。冷指空作者缓存和新进程，暖指同一进程仅重建变更包；并未清系统磁盘或 GPU 驱动缓存。计时分别为开始保存到签名解析结束、解析结束到首次实际命中（包含工具间隔）、发起检查点回放到目标提交帧、提交帧到服务整理完回执（不含客户端阅读时间）。这是端到端实验，不是纯 Hook 切换或渲染性能数字。
