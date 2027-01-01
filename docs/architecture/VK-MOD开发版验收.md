# VK MOD 独立开发版：从 S3 到 S8 的本地验收

新增 [PC / 安卓 P0 同包验收](../../tools/mods/p0.md)：以一次性签名夹具跑两个宿主、两个管理器、私有引擎槽与 Android 仪器测试，和下文的具体内容示例分开计数。

**仅本地、未发布。** 本页与[实施手册](VK-MOD系统实施手册.md)配套。不是兼容 RW 的加载器，不从玩家安装目录加载 DLL，亦不随主发行开启。`PAL4_MOD_COMBAT` 仍为显式构建选项。以下 Linux/Android 结果不代表有可玩的图形发行版。

## 先验收什么

1. 用全新私有用户目录打开 `--world <灯屿根目录>`。仅有 `lantern.isle` 和 `lantern.log`；方向键移动，空格交互/攻击，F5、F9 存读，Esc 离开。拿灯、开战、战斗中存档、退出，在新进程继续直至渡船离岸。无需仙四基础包、CPK 或普攻提供者。
2. 切回仙四私有 M01 档。先选 `classic`，再选 `four`、`chain`，观察第四名角色、行动条、敌方血量和倍速。`chain` 仍是四人，但物理提供者换成 `demo.tactics` 的护甲/穿透规则；它调用 `combat.chain`，不知道实现它的是 `demo.link`。
3. `pc` 配置带支线、换装层和神剑。用 **1000 文测试档副本** 对比未购买、购买、少包和重新挂载。自由探索时按 **Ctrl+B** 看扩展背包、可用金额和赠品；提示还在时 5 秒内再按一次购买，不按即取消。只保存扩展扣款凭据，不把替代余额写回 DAT 的基础区。**Ctrl+M** 打开已配置的本机管理器，标题设置页也保留管理入口。剧情、对话和战斗中不能购买。`verify.py` 通过测试请求走结算，`verify_offer.py` 向私有预览进程投递 Ctrl+B，单独验证实际输入、提示和结算。
4. 在 Q01 固定视角验收门牌、低配提示、替换整个前向程序。`dusk` 不是单材质调色；`rune` 的亮青色十字是局部线索。不要用启动后别的地图没出现门牌来判断加载失败。
5. 用[编辑器与 MCP 回归](../../tools/mods/dev/README.md)检查固定种子、同一场战斗和失败恢复。`runtime.apply` 的成功仅表示特定代被接受；必须比对 `runId`、命中与结算。公式可在同进程换代，资源归属或内容变更须重建章节，运行中的等待栈不能直接换掉。

[交互入口](../../tools/mods/review.py)读取本机独立目录的 `review.json`：`manager`、`exe`、`data`、`world`、`sets`、`chapters`、`original`、`funded`、`won` 分别是本地管理器、VK 程序、原版数据、灯屿、服务配置集、支线配置集、三个测试存档的绝对路径。`python -B tools/mods/review.py <配置文件> trial`。其他模式：`base return party chain direction dusk rune isle manager`。`without` 和 `restored` 另需 `progress`，使用同一份寿阳来源档，分别装入仅换装和完整配置。各有独立 `sessions/<模式>`，只首次复制 0 号槽。普通试玩不继承自动化的显示器、输入或剧情驱动，既不重置玩家配置，也不复用个人存档。不要把任何正式签名密钥放入此目录。`12-editor.cmd` 调用 [studio.py](../../tools/mods/dev/studio.py)，为每次本机作者会话创建单独的开发密钥、工程、私有档、编辑器设置和 MCP 配置片段。密钥不随 SDK 分发。

## 按依赖顺序重建

- 从独立工作树启动。所有以下路径均以该树根为基准；建立新的树外构建/证据路径。先按 [S1](../../tools/mods/README.md)、[S2](../../tools/mods/combat/README.md)准备本地依赖、TypeScript、Wasm Clang、签名测试密钥和 VK Windows 依赖。`$data` 指向只读原版 gamedata，`$slot` 为可从 M01/1、10600、主角经验 90 继续的测试副本；`$out` 下的执行子目录要求不存在。生成快照测试务必用**隔离的**用户根 `$fixture`，不要复制真实用户目录。
- MinGW/Ninja：`cmake -S game/core/mods -B $vm -G Ninja -DPAL4_MOD_DEPS=$deps -DPAL4_PHYSICAL_FIXTURES=$physical`，`cmake --build $vm -j3`。用当前源码的 `tools/mods/combat/prepare.py --host $vm/pal4_mod.exe --key $key --clang $clang --root $physical` 重建签名普攻样例，保留 S1 的 `PAL4_MOD_FIXTURES`，再 `ctest --test-dir $vm -j1 --output-on-failure`。旧 S2 包缺少五种必需策略，VK 章节启动会拒绝，而不是回到硬编码公式。
- MSVC x64 / Ninja Release：正常配置 `game/ports/windows_vulkan`，额外给 `-DPAL4_MOD_COMBAT=ON -DPAL4_MOD_DEPS=$deps -DPAL4_COMBAT_HOST_FILE=$vm/pal4_combat_host.dll -DBUILD_TESTING=ON`。Vulkan SDK 还需 shaderc、SPIRV-Tools 的头、导入库和共享库。`$vk` 是独立构建目录，非发行包。切换编译器、编译定义或公共对象布局后须确认 Ninja 正确跟踪本地化 MSVC include 输出，有疑问时用新构建目录。不要把旧 DLL 与新播放器混用。
- 启动器单独配置 `cmake -S launcher -B $launcher -G Ninja -DBUILD_TESTING=ON`。下面每条命令串行运行。现场动作由 [voyage.py](../../tools/mods/story/voyage.py) 等脚本重新枚举 4K 屏、隔离用户根；自动 `--play` 以 `PAL4_TEST_DISPLAY=1` 执行，并核对实际屏幕和跳过恢复显示器的回执。

```powershell
cmake --build $vk -j3 --target pal4-windows-vulkan pal4_windows_launcher_contract pal4_vk_player_options_tests pal4_portable_script_stack_tests pal4_portable_trade_tests pal4_layer_story_tests pal4_layer_snapshot_tests pal4_layer_trade_tests pal4_layer_archive_tests pal4_formation_rules_tests pal4_actor_extension_tests pal4_presentation_tests pal4_scene_inspector_tests pal4_mod_render_tests
cmake --build $launcher -j3 --target pal4_update_manifest_contract pal4_launcher_flow_contract pal4_launcher_ui_contract pal4_data_import_contract
ctest --test-dir $launcher -j1 --output-on-failure
python -B game/tests/test_layer_dependencies.py
python -B -m unittest discover -s tools/portable -p test_pal4_data_package.py
$exe="$vk/pal4-windows-vulkan.exe"; $vmhost="$vm/pal4_mod.exe"
$import="$launcher/pal4_data_import_contract.exe"
& "$vk/pal4_layer_snapshot_tests.exe" $data $fixture "$out/snapshot"
& "$vk/pal4_layer_story_tests.exe" tools/mods/story/demo.trial/content/entry.story "$data/script.cpk"
& "$vk/pal4_portable_trade_tests.exe" $data
& "$vk/pal4_mod_render_tests.exe" tools/mods/render "$out/shader-cache"
$author=@('--host',$vmhost,'--key',$key,'--clang',$clang)
python -B tools/mods/story/prepare.py @author --output "$out/story"
python -B tools/mods/services/catalog.py @author --render --output "$out/sets"
$game=@('--exe',$exe,'--data',$data)
python -B tools/mods/story/verify.py @game --launcher $import --packages "$out/story" --output "$out/visits" --slot "$out/snapshot/save/9.dat" --poor $slot
python -B tools/mods/story/verify_offer.py @game --profile "$out/story/pc" --slot "$out/snapshot/save/9.dat" --poor $slot --output "$out/offer"
python -B tools/mods/services/live.py @game --sets "$out/sets" --slot $slot --output "$out/battle"
python -B tools/mods/actors/verify_draws.py --sets "$out/sets" --output "$out/battle" --names classic four --require scene story combat
python -B tools/mods/actors/compare.py @game --host $vmhost --sets "$out/sets" --slot $slot --output "$out/costume" --exact
python -B tools/mods/network/verify_vk.py @game --profile "$out/sets/parallel" --slot $slot --output "$out/lan"
python -B tools/mods/render/verify.py @game --sets "$out/sets" --output "$out/scene"
foreach ($profile in 'classic','replace') {
    $env:PAL4_MOD_ROOT="$out/sets/$profile"
    & $exe --replay-story-rules $data
    & $exe --replay-economy-rules $data
}
Remove-Item Env:PAL4_MOD_ROOT
```

每个非零退出码均应单独调查。管理器/引擎、非 PC 探针、独立世界和开发会话分别见 [管理器](../../tools/mods/manager/INTEROP.md)、[引擎](../../tools/mods/engines/README.md)、[灯屿与换机](../../tools/mods/world/README.md)、[开发会话](../../tools/mods/dev/README.md)。[离线 SDK](../../tools/mods/sdk/README.md)的 `--matrix --contracts $vk` 同时跑作者包和本机契约，不从网络下载游戏内容。发布工具是本地自测，不能调用远程上传。

## 迁移和生效边界

| 领域 | 官方实现及替换点 | 设备和宿主仍负责 |
| --- | --- | --- |
| 物理命中与队伍 | `pal4.base` 的 TS + Wasm、`combat.physical@1`、`combat/formation`。分别替换服务和资源。旧物理公式在 MOD 构建只做回放对照。 | 状态机、目标与碰撞合法性、数值边界、实际结算和动画。`demo.tactics` 替换物理框架，不是把全部原生战斗状态机搬到 TS。 |
| 剧情 | [官方模块导入与冷入口](../../tools/mods/story/ROOT_RULES.md)在第一条剧情执行前绑定。`scope=*` 让通用 CSB 导入器覆盖未重写的模块，签名锚点可以替换演出调用。`EarthBall` 及两个结构化入口有独立回放。 | 原始数据留在用户 CPK。未转译的指令仍由脚本 VM 解释，不能称所有剧情都已改写成 TS 或全部章节逐场等价。 |
| 任务、经济与层 | [交易策略](../../tools/mods/story/ECONOMY.md)（商店、委托、价格和额外赠品），[支线](../../tools/mods/story/ENTRY.md)（镜像房间借用 M01 场景资源）。神剑只是扩展购买凭据和临时攻击增益。 | 库存和角色主档独立。层挂载要校验世界、作者、版本、依赖及安全点，缺失层保持原字节。购买失败不能写半笔，剧情不能回滚主线。 |
| 演出与角色 | `presentation/services`、`actors/wardrobe`、`combat/clock`、[原生角色绘制覆盖](../../tools/mods/actors/README.md)。动作与材质快照不改写原 DFF。 | 设备输入、原始模型、硬解和音频设备。演出时钟测试不是所有硬件的播放验收。 |
| 渲染 | `shader/forward` 是默认程序，`shader/target` 选槽，其他已选 `shader/` 键动态枚举并校验签名、锁和代。支持多个私有同名辅助函数、必需能力拒绝与可选能力回退。 | SPIR-V 验证、资源分配和实际 Vulkan 提交。无增强时零临时附件；调度测试不等于多 Pass AO 或 VR 实测。 |
| 自建世界 | [灯屿](../../tools/mods/world/README.md)先于仙四启动器与物理提供者分流。签名包定义地图、交互、战斗和胜利。 | 通用输入、显示、文件、签名和保存。独立世界不强制依赖仙四基础包。 |

[网络](../../tools/mods/network/README.md)默认不运行。只有活动锁授权且玩家显式选择本机会话才创建桥。Ctrl+Enter 进入聊天，Enter 发送，Esc 取消。位置投影显示远端标记，不同步战斗或主档。管理器所示安装、候选、实际锁、资源读取、正式结算是不同事实；读过某包不能证明它绘制了当前像素。

## 换机与回归

`transfer.py` 每段先复制到私有槽，再用真实路径输入与剧情驱动产出新 99 号存档；不录制或保存 VM 栈。以 `--steps` 从最近的完整槽继续，不从未安全退出的进程捡中间状态。`audit_route.py --first <手机返回档> --output <新JSON> <各段目录...>` 复核仓库原路线断言、父输入字节、血缘和层摘要；`repatriate.py` 再通过启动器导入，分别无支线、有支线、重复启用三次冷读。`--assist-market` 只用于诊断主线交接；它和原 M03 狩猎脚本使用保血，不可写成普通难度战斗通过。所有带定位和阶段定位的用例都是分段回归，不是自然徒步通关。

## 本机证据（不作为公开兼容性承诺）

本批次工作区为 `I:\PAL4\worktrees\vk-mod-s2`；所有下述相对证据位于树外 `I:\PAL4\objs\mod-s4`。编辑器单独在 `I:\PAL4\worktrees\pal4-editor-s3`。**不要**用游戏盘目录作为输出。`Review-S8/index.html` 引用原始采集帧的本机副本，由 [review_report.py](../../tools/mods/review_report.py) 从验收结果生成。`Review-S8/*.cmd` 是本机交互入口。不同采集轮次保留各自播放器/锁，旧回执不代替新一代实测。

| 用例 | 实际核对 | 回执 |
| --- | --- | --- |
| S3 编辑器、CLI、MCP、VK | 最终复测 PID 115948 内第 512→1024 帧，代 1→2，初始 197，更新前后 172 / 165。输入和随机流相同。坏编译、旧请求、脚本等待和异常恢复独立检查。单轮暖态保存→构建约 1.50 秒，构建→首次命中约 12.18 秒，包含测试工具和回放时间。 | `accept8t/field-01/agent/result.json`、`accept8t/story/agent`、`accept8t/timing-ms.json`；此前 S3 三轮分布见开发会话文档。 |
| S3 一键作者会话 | 清除既有 NODE_PATH 和 PYTHONPATH 后，以验收配置启动。从生成的 MCP TOML 启动 stdio 服务，实查 16 个工具与相同会话 ID；独立编辑器探针、语义调用和 GUI 选择通过。 | `studio.log`、`Review-S8/sessions/editor/03a3fa760d8f422597b4cba8577c1227/preview/mcp-tested.json`。 |
| S4 M01 支线 | 6 个冷进程。临时领队 1002→1001，真实胜利，额外物品 3000 数量 1→2，1000 文扣 200、攻击 +50，拔掉回到 1000，重装两次不重扣、不重发。余额 60 的档不购买。对白中断另进程续接到同一奖励。 | `fundedt2/evidence.json`；恢复层摘要 `410dda4d5d3b74a25d16a07d3117bcf40958f36275b2bae5fde8835f0ae849b5`。 |
| S4 扩展背包 | 私有预览内投递实际 SDL 快捷键，第一次查看、第二次购买、第三次再查显示 1000→800→800，基础 1000 不变，攻击 +50。另一进程 60→60→60，战斗中额外按键无交易。 | `offert3/evidence.json`，第 80 和 83 帧实图。 |
| S4/S8 手机返回档 | SM-G9810 无界面续存后，在 Windows VK 缺包配置下分 6 段推进 10600→20300→20600→20800→20900→21600→21700，仓库原路线 16 条断言通过。逐段检查父输入、世界、血缘、主档推进、层字节不变。寿阳经启动器导回，三进程主线 21700、1936 文、经验 3809 均相同；无包不投影，有包赠品 10→11，再启用仍 11。神剑未买，不自动扣款。 | `audit-route-q.json`、`back217t/evidence.json`。前半段采用先前独立构建，回读使用最后一版。`market8s` 普攻团灭，导出被拒绝；通过链的太平村和狩猎两战使用保血，非普通战斗通过，也不是手机自然通关三章。 |
| S4/S8 Linux 返回档 | WSL 缺神剑及支线，换装保留，续存后由启动器重导。三进程分别验证无包和两次重装，基础 1000、扩展 800、攻击 +50、赠品 1→2，旧胜利不重放。 | `lx8s/receipts/layer.json`、`backlxt/evidence.json`。 |
| S5 四人、框架与角色 | 真实 1001–1004；切换框架后在结算轨迹验证连携接口。独立换装三轮只改启用集，场景差异框 [333,278,502,600]，战斗 [435,205,528,302]，两帧还原均无差异。剧情 C01、探索 C02/C03、战斗 Z01 和投影提交可追溯。 | `field8t/{classic,four,chain}`、`actor8t/comparison.json`。 |
| S5 网络 | 仅私有 TLS 回环。发现暂停后采最后一帧可能错过聊天，改为核对首次真实双提交并处理短暂文件占用。连续三次同图→异图→重连均记录 2→1→2 次绘制，包含聊天。 | `nets-1` 至 `nets-3` 的 `evidence.json`、对应帧及 `relay/draw.jsonl`；末轮 `net8t` 为 2→0→2，异图采帧时聊天已隐去。不宣称独立出口、远程多人通关或同步主档。 |
| S6 替换与恢复 | 五套配置 × 新进程重建各一次，共十次。默认程序与原图一致。门中心 (390,293) 命中 Q01 BSP 的 sector 24 / material 37（fz02），四作者改变 5079 像素，参数修改不重编。坏候选定位到 `demo.detail/shader/detail.glsl:10` 并保留上一帧。整套替换改变 479589 像素。 | `render8t/evidence.json`，每组有 `cold` / `reopen`、错误及恢复画面。青色提示是读图线索回归，不能代替完整解谜操作。 |
| S7 安装、配置与引擎 | 管理器 14、引擎 3、网络 4；启动器 CTest 8、便携打包 19。真实 Tk 和冻结 exe 均完成四包来源诊断与回滚；A 健康→B 无效配置拒绝→A→C→回 A。发现首次 `--play` 参数未被 Windows 宿主识别，修复后实启私有 22 号档，确认奖励与余额。 | `ui-standalone/proof/gui-self-test.json`、`healtht/verify-vk.json`、`handofft/evidence.json`。后者使用 GUI 同一交接函数，不包含手点设置页的确认。 |
| S7 离线 SDK | 0.2.0-s8-dev，197 个文件，27 个实际签名工程全部激活，三套等价配置、八组冲突、八种拒绝、X01–X12 与七项本机契约。包级结果不是每台设备的玩法实测。 | `sdk8-4.zip`，SHA-256 `0d44dc60fd5b89e396e01f97fdf646b41864eb24c07aed9f01590d0962fb6363`；`sdk8test-4/matrix/matrix.json`。 |
| S8 规则 | Q01.func2002 九条分支、M01.func2003 两条分支、M01.EarthBall 及独立 AS 控制样例。商店原行为与官方规则相同：380→335→341；替换后买价 12×3，视图 344，基础仍 380。关闭官方必需策略测试得到 `chapter.missing`。 | `classic-story-q.json`、`replace-story-q.json`、`classic-economy-q.json`、`replace-economy-q.json`。真实 CSB 另进程服务轨迹，不以 VM 等价推断全游戏视觉等价。 |

| 设备 | 同包、存档及玩法 | 动态渲染 / 手段 |
| --- | --- | --- |
| Windows VK · RTX 4080 SUPER | 通过上述指定用例；灯屿两个进程、21 帧，战斗存档 HP 9、敌 6，恢复后获胜 HP 6。主线另列，未全流程通关。 | 通过。800×600、1×，四模块冷编译 99.09 ms、暖编译 0、进程峰值 557080576 字节、合成帧 GPU 7.46 ms。屏蔽导数/光照能力后仍有 3 个模块和 899 个青色提示像素，高档 6 个模块 912 个。 |
| Android · SM-G9810 | 通过签名灯屿命令行战斗与存读、缺支线时保留未知层并续存，`ad01-results`。在私有 NDK shell 中执行，不是安装 APK 或在手机上推进三章。 | 安卓图形、触控、影片和设备编译未测。 |
| Linux x64 · WSL Ubuntu | 通过命令行签名灯屿、战斗存读及缺神剑/支线时保留层，`lx8s/receipts`。 | 原生桌面图形、声音与动态编译未测。 |
| Switch / macOS / iOS / VR | 未测。无对应设备证据。 | 未测。双视图、编译成功、能力屏蔽不当作实机或头显。 |

灯屿的跨端锁为 `7253b69793447ffeedea54675fe71b8a5ead40bce4f8b2eeaafc0391b3ae68f4`。只复用签名内容，不共用不同平台的原生宿主。S4–S8 分支不是发布门禁已绿；公开发布、签名发布目录、Steam 安装及玩家存档均不在本次操作范围。

### 本地验收入口复核

`Review-S8/12-editor.cmd --check` 在验收目录里原样启动，生成会话 `82480bbfaa7842a393dcf664013ff4d9`，从该目录 `preview/mcp.toml` 实际连接，`preview/mcp-tested.json` 及 `preview/editor/gui-out.json` 对应同一次启动。每次新建的配置只对当前运行的会话有效，不要复用已经关闭的会话地址。

`Review-S8/index.html` 的 16 张图片和 11 个回执/文档链接均已检查。另在 `review-proof-t/sessions` 下对 `trial`、`without`、`restored` 三个试玩入口注入隐藏测试参数，使用实际 `--play` 启动；三次退出码均为 0。后两个目录的起点档逐字节相同，缺包时只读换装，重装时 10→11，不回卷寿阳进度；各目录 `test.json` 记载启动参数和观察值。这不是手动游玩全部入口。最终播放器的 `classic/replace` × `story/economy` 四份回放 `*-t.json` 与上轮 `*-q.json` 逐字节相同。

## 隔离对照

最后一次本机验收播放器位于 `stable8t`（SHA-256 `78acc162c19bdd572be70e92fd6454d21eadf3059800eb22508746a7bfee6192`）。同一独立工作树另设 `stock` 全新构建，`PAL4_MOD_COMBAT=OFF`。2293 条播放器构建命令未引用该开关、MOD 宿主、shaderc_shared 或剧情回放入口，输出无 MOD 宿主 DLL；VK 参数、脚本栈和真实商店测试通过。移除 MOD 环境后启动独立普通播放器，私有 0 号槽已进入 M01/1，主线 10600，控制器及 HUD 生效。见 `stock-build.log`、`stock-play/logs/runtime.log`。此对照不是构建或覆盖主发行包。

## 回退

使用独立引擎槽回滚，或在另一个私有目录检出 `44009e381`（S3）、搭配独立编辑器 `59bcf74`，重新构建该代基础包。不得将旧可执行文件覆盖新安装，或让旧宿主写入分层档。独立目录下的原始 0 号槽、未知层、私钥与验收回执分开保存。原始档、游戏素材、本地密钥、引擎二进制与采集图片不入库。
