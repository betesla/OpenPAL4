# Android 模拟器：真实 Vulkan 游戏与签名 MOD 回放

本目录只接受专用 AVD、`emulator-N` 序号和 debuggable 应用 `org.pal4.port.vkmods.library`。不会卸载应用、改动玩家包，或选择其他设备。使用本地原版 CPK、音效和 UI，不从互联网取游戏资产。测试 APK 只带 `pal4.base`；所有测试作品经实际管理器导入，不编进 APK。

## 首次准备

- 创建独立 x86_64 AVD，使用 Android 35，建议磁盘至少 16 GiB。按宿主能力启用 GPU；从游戏 `runtime.log` 检查实际 Vulkan 设备。不要用手机或 CLI 结果代替。
- 在独立 Android 构建根设置 `-Ppal4ApplicationId=org.pal4.port.vkmods.library -Ppal4Abis=x86_64 -Ppal4ModManager=true`，使用只含已签基础包的 assets；按项目并行预算构建 `:app:assembleRelease`（本地调试签名，不是 publicRelease）。安装到该 AVD。用相同的调试 keystore 签测试 APK。
- `$data` 是本地游戏的 gamedata；`$ui` 是已部署的 RmlUi 目录，要求 deployment.json 中列出的文件完整、哈希一致。原脚本不验证 PC 上的本地美术改动；若需**精确复现当前 PC 实际画面**且 UI 已被本机修改，可用 `snapshot_ui.py $ui $newSnapshot` 生成独立私有快照，查看 changes.json，再传 `--ui "$newSnapshot/ui"`。不修改原始目录，也不以官方清单名义发布该快照。

~~~powershell
$r = "tools/mods/ports/android_game"
& "$r/build-instrument.ps1" -BuildRoot $gradleOutput -Scratch $newInstrumentRoot -Sdk $sdk -KeyStore $debugKey
$argsCommon = @("--adb",$adb,"--serial","emulator-5596","--avd","vklibrary","--data",$data,"--ui",$ui,
                "--instrument-apk","$newInstrumentRoot/run.apk","--seal",$seal)
python -B "$r/replay.py" @argsCommon --output "$lab/stage" --prestage
~~~

先由应用创建 scoped-storage 下的游戏目录，避免 shell 所有的目录令应用无法读取。首次准备拒绝接管没有标记的已有数据。测试包在私有存储中按哈希比对并安装 UI。重放时核对部署身份、原始 CPK、UI 清单和 APK。Windows 输入流不直接交给 adb shell 传二进制：先 push 到专用目录，在设备内复制到私有目录，再读回 SHA-256。外置块依签名描述符检查，实验室预置缓存不等于已验证用户的 SAF 导入界面。

## 现场画面和战斗

~~~powershell
# 保证该实验应用没有尚在运行的玩家进程。
python -B "$r/replay.py" @argsCommon --fixture "$profiles/drops" --slot $dat --duration 20 --output "$lab/field"
# 待该独立应用退出后，使用全新私有存档目录执行固定的 M01 回放。
python -B "$r/replay.py" @argsCommon --fixture "$profiles/drops" --slot $dat --route --duration 280 --output "$lab/fight"
~~~

普通模式取未被占用的 0–99 槽并启动真实 `VulkanActivity`，不注入战斗，不猜测触屏坐标。可根据实际画面用 `--actions` 提供带时间的 tap 或 swipe。`--route` 使用与 PC 相同的 10600 DAT、输入文件、相对镜头导航、战斗种子及常规攻击策略，Android 不传桌面专用加速参数。只允许调试版本使用固定目录中的输入；不能从外部传任意引擎参数。测试使用实际运行时和渲染器，不代替作者自定义战斗及触控体验。

每次测试调用 AndroidMods.initialize、信任绑定、previewFile、confirmBatch、apply、prepareLaunch 与 AndroidPlan.check，并比较 PC 生成锁。保留 setup、锁、设备日志、原槽、截图和可获得的会话文件。`gameplayVerified:false` 表示**采集器不自行判定**；另用 [双端结果比较](../../library/tests/compare_battle.py) 复核两个玩家的活动锁、实际战斗及结算。不能以 Activity 启动、挂载成功、只显示一帧或先前日志宣称通过。

### 仅准备管理器

在已有标记的专用模拟器、同一私有 APK 和有效封存记录下，可将上面的 `--route --slot …` 换成 `--manager-only`。保留 `--fixture`、`--instrument-apk`、`--seal`、`--data`、`--ui` 等参数；不能与触控操作、存档或首次部署混用。按同一套签名、块校验和原生安装流程准备候选库并应用指定配置，核对本地与设备活动锁。此操作会修改实验室管理器，不复制试玩存档，不启动游戏。凭据中 `guiVerified` 和 `gameplayVerified` 都是 false。另需使用真实管理器进行依赖、取消冲突和回退操作，不能把后台安装当作界面测试。

### 原地升级实验室

同签名覆盖安装不会清空现有仓库。桌面计划的官方包摘要与已安装包不同时，重新构建本目录的 instrumentation，使用当前 APK 内置包的正常预览、签名校验、确认和事务提交；不替换信任根、不改仓库文件、不使用指定的外部基础包。APK 内置摘要必须与计划完全相同。查看 `setup.txt` 的 `baseUpgrade`、管理器锁、`last-session.json` 和回读 APK。此步骤是隔离实验室显式对齐基础版本，不代表普通玩家更新 APK 时已更新基础包。

冷启动 `am start -W` 可能在首个 surface 出现前报告超时。仅对使用唯一运行号的战斗路线，允许等待该次新目录的事件文件；无新事件仍失败，保留 `start.json` 和原始 `launch.txt`。启动成功也不等于胜利，仍须核对完整操作、结算和回场。

### 跨回合输入策略

PC 的 `ports/p10/replay.py`、模拟器 `replay.py` 和 `library/tests/encounters.py` 均支持 `--opening-stunt ACTOR RECORD --stunt-casts N`，默认 1 次，上限 8 次，只适用于隔离战斗回放。不改人物属性、库存、怪物、时钟或胜负。角色必须在输入档中拥有相应技能；练习档与原始档的哈希分别记录，不能混用。

下一次选择必须来自同一角色更晚的回合。每次重开实际列表，不能沿用上次的行号或已经死亡的目标。单目标技能从选择器进入目标确认；无需目标光标的技能检查同一回合该角色新进入的有效任务，不借用下一次普通攻击的按键。请求两次但只有一次即使战斗胜利，也不是该输入计划通过。`ledger.py` 重新读取策略、双方回执和实际选择／目标事件顺序。验证技能的真实伤害、资源扣费和动画还需检查战斗帧，不能从输入成功推导。

### 专用模拟器的传输文件

每轮使用新的 UUID，`fixture.json` 的 `consumeUploads` 必须回显本轮 UUID 才启用传输副本回收。仅在专用可调试测试仪器内，新上传的散块通过长度、摘要校验并落入正式缓存后，移除该次上传的重复块；签包还需等待实际安装、启用及原生锁校验通过，并与已验证的安装摘要复核。`setup.txt` 的 `consumedUploadBytes` 是本次消费的逻辑字节，不是磁盘剩余空间。不会遍历其他轮次，不清理正式仓库、回退代、路径输入或存档。旧版仪器没有消费回执，不能据此假定已释放空间。

### 无声录像的原文件回读

在专用调试模拟器里，应用写出的 `silent.mp4` 可能只有所有者能读。`adb shell` 能列出大小不代表能读文件；不能把权限错误当作编码失败。使用单独的同签名测试仪器，不调整权限、不覆盖玩家录像。先在原操作记录中确认本次唯一新增目录、`pending.mp4` 消失及最终大小，退出测试应用。

~~~powershell
& ./build-instrument.ps1 -Recording -BuildRoot $build -Scratch $newFolder -KeyStore $labKey
# 使用已核对标记、APK、证书与应用进程的 vklibrary 专用模拟器
& $adb -s $serial install -t "$newFolder/run.apk"
$ticket = [guid]::NewGuid().ToString('N')
& $adb -s $serial shell am instrument -w -e clip $clip -e bytes $observedSize -e deployment $deployment -e ticket $ticket org.pal4.port.vkmods.library.recordingproof/org.pal4.port.RecordingProof
~~~

仪器仅从固定实验包的 `PAL4/recordings/clip-…/silent.mp4` 读取已发布文件，按观测长度和两次读取摘要检查。在该包私有缓存新建 `cache/recording-proof/<ticket>.mp4`；拒绝符号链接、非实验部署、超过 128 MiB 的文件和重复票据。检查返回码 -1、ticket 和名称，再使用 `adb -s <serial> shell -T run-as org.pal4.port.vkmods.library base64 cache/recording-proof/<ticket>.mp4` 传输副本，解码后独立复算长度和 SHA-256。最终仍要对原始 MP4 核验编解码、声轨、时长、逐帧时间戳、实际画面变化和恢复行为。原封存引擎及回放仪器不需要改动。

### 从标题开始的隔离剧情回放

专用 Android MOD 实验构建通过固定的 `story_new_game` 测试入口，在新的 `files/vk-story-new/<run>/` 下接收与 run 匹配的一次性 `story.input`、`inputs.txt` 和 `waypoints.txt`。不接收任意路径或透传启动参数，不复用旧日志和存档。Windows 主机传输时按二进制做 Base64 编解码，并在设备上计算 SHA-256 校验；不要用受换行转换影响的文本管道比较桌面路线或 DAT。

标题新游戏和答题使用与 PC 相同的 SDL 事件，前一帧观察结果用于下一帧输入。必须通过游戏真实题目、教程、设置落盘和标题选择。只有隐藏、有明确私有存档根、有时限和目标剧情的完整回放才接受 Android 标题参数，不启用桌面键鼠快捷键。剧情加速不代替过图、战斗或存档。到达 10300 必须同时留下实际场景、路径观察、游戏内导出和本次配置锁；单看 adb 启动成功或文件出现不够。

开启固定种子的 `--test-combat-inputs` 时，`combat-inputs.jsonl` 可含 `event=native_death` 观测行。它有独立的 sequence 和 actor，不是额外战斗帧。核对决策是否采纳、标志变化、实际生命值、复生通知和两类技能列表中该 ID 的有效数量。0→0 不能当作消耗了技能；未出现复生标志也不能当作已复生。

`story_relay` 是同一实验包的第二段，限 `vklibrary`。将前一轮 run 与新 run 记入 `files/vk-story-relay/<run>/relay.input`，格式为 `relay-v1:<run>:<前次 run>`，两个编号均为 32 个小写十六进制字符。另附 inputs.txt、waypoints.txt 和七份转场路线（文件名按 `VulkanActivity` 内白名单）。不从电脑上传替代存档；只接受前一段带匹配标记的 `save/99.dat` 原生导出，在新目录复制为 `save/0.dat`。先按返回日志证明上一段达到 10300，再比较两档摘要。第二段以 20300 和新原生导出为验收条件，最多 3600 秒，超时不算通过。加速回放不能代替正常速度的帧耗时记录。
