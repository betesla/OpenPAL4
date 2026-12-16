# 原版 PAL4.exe 与 VK 特效逐项对照

左列为原版 PAL4.exe 的实际客户区截图，不能用项目 RW 版、VK 参考渲染或贴图预览代替。右列为 PC VK 的独立测试入口，非安卓录屏。只在本地生成对照，不提交资源、脚本副本、截图、私有测试包或游戏存档。

## 流程

以下命令从仓库根目录运行。需要 Python 3.11+、Pillow 10.1+；Windows 采样另需 pywin32。使用同一份 Effect.cpk，核对两端 SHA256。变量 `$scripts` 是解包后的 script 目录；`$root` 为本轮新的输出目录。

1. 清点资源并生成播放顺序。优先普通特效，把会影响镜头的 CA 组放在最后并用独立进程分批采集，以免镜头切回先前位置。HEF 由单独的 LoadEffectFromXmlFile 加载，需要相应的轨迹或挂接上下文，不能换扩展名当 EFT 播放。

```powershell
python tools/portable/effect_inventory.py $scripts -o "$root/inventory.json"
$items = (Get-Content "$root/inventory.json" -Encoding utf8 -Raw | ConvertFrom-Json).effects
$items | Where-Object type -eq eft | Sort-Object { $_.id -like 'CA*' },id |
  Select-Object -ExpandProperty id | Set-Content "$root/order.txt" -Encoding utf8
```

2. 以 Windows VK 构建目录和游戏使用的 atomic_basic shader 为输入。返回值 2 表示有单项异常，保留 capture.tsv 并继续检查，不等于这一批全部失败。

```powershell
cmake --build $build --config Release --target pal4-vulkan-effect-capture -j8
& $capture $gamedata $vertexSpv $fragmentSpv "$root/order.txt" "$root/vk"
```

3. 在**独立的原版测试副本**中，只启用 PAL4Plus CS 1.3.1 和下述私有内容包。`$baseline` 指向 1.3.1 的 gamedata/editData/script。生成器检查脚本摘要，写入新目录，绝不直接修改游戏。用 p4mod pack 以 mod.json 和 content 打包，在副本安装并确认 Q01.cs 的实际提供者为 local.fx_audit。不要在正常游戏中启用，它会接管新游戏入口。重复安装要更新私有包版本。

```powershell
python tools/portable/effect_original_fixture.py --baseline $baseline --scripts $scripts --order "$root/order.txt" --out "$root/fixture"
```

4. 每次可见测试前重新枚举显示器，遵守工作区的测试屏幕约定。原版副本使用 800×600 窗口、关闭宽屏和无边框、禁用 DPI 拉伸，保持窗口可见。停在标题画面，确认副本进程号和 loose_file_load.log 正在记录带 UTC 时间的 override 事件。先运行采样，再选择“新的开始”。按 names.json 将 QA0000 等别名映射回原始文件名，EFT 内容不变。普通采集只读指定进程的窗口与日志；另开 --record-clock 时只读原版任务、镜头及随机状态。采集器不启动游戏也不发送输入。

```powershell
python tools/portable/effect_original_sample.py --pid $gamePid --names "$root/fixture/names.json" --log "$copy/mods/loose_file_load.log" --out "$root/original"
python tools/portable/effect_sheets.py --inventory "$root/inventory.json" --root $root
python -B tools/portable/test_effect_compare.py
```

5. 用浏览器打开 overview.html 查看全图速览，或打开 index.html；可加 #H_065 直达某一 EFT。方向键上下换项目、左右换时间。可导出人工复核 JSON。仅需快速浏览时运行 effect_compare.py 代替 effect_sheets.py，不生成指标和长图。缺帧时用新的顺序文件和独立目录重拍缺失项目，按原始编号整组替换，不要拼接不同轮次的帧。

## 后台原版采集与场地隔离

- 使用本仓库 `tools/portable/original_observation` 构建的私有观察版，不能用只支持初始摆放的旧运行库。每次启动前用 `EnumDisplaySettings(ENUM_CURRENT_SETTINGS)` 复核 3840×2160 副屏，坐标使用枚举的桌面边界，不从 DPI 缩放后的窗口尺寸猜模式。按 `--background-visible`、`PAL4_COMPARE_NONACTIVATING=1`、`PAL4_COMPARE_SCRIPTED_INPUT=1` 与该屏内的 `PAL4_COMPARE_WINDOW_LEFT/TOP` 启动。检查 NOACTIVATE、客户区、后台指针隔离日志和前台窗口。只向已核对 PID 的私有客户区投递消息，不设置前台、不重定位或限制系统鼠标，不使用全局点击。未满足条件时只跑隐藏 VK，不退回前台自动化。
- `--isolate` 在每两个特效之间由测试脚本重新加载 Q01 N01，恢复镜头后再播放下一项；不改待测 EFT。可解决移到另一网格后仍消耗共用随机数的问题（H_022 后的 H_168、H_203），仍需检查逐步状态，不构成自动通过。
- 远网格在原版可能不显示模型。`--stage 解包后的Q01/N01目录 --isolate` 在私有内容包保留室内世界树和扇区包围盒，折叠房间面片、隐藏道具与 NPC，在 (7,48) 原位对照；源文件摘要不匹配即拒绝生成。不修改特效、贴图或采集结果。采集时仍出现房间物件、角色或缺失模型的批次只供诊断。

## 同帧、同随机状态的 RGB 验收

仅使用私有原版测试副本。以下是独立于普通 7 帧筛查的流程；每轮使用空输出目录，清单、顺序和文件名相符。重新生成并安装 fixture 后先启动原版、等采样器就绪，选择新游戏。只读采样器校验 PAL4.exe 的 SHA256 和加载基址；版本不匹配不读偏移。正常游戏及 Android 不依赖原版进程、此工具或记录文件。

```powershell
python tools/portable/effect_original_fixture.py --baseline $baseline --scripts $scripts --order "$root/order.txt" --out "$root/fixture" --quiet-scene
# 按上面的步骤安装、启动私有副本，取得 $gamePid。
python tools/portable/effect_original_sample.py --pid $gamePid --names "$root/fixture/names.json" --log "$copy/mods/loose_file_load.log" --out "$root/original" --record-clock --sync
& $capture $gamedata $vertexSpv $fragmentSpv "$root/order.txt" "$root/vk" --replay "$root/original"
python tools/portable/effect_sheets.py --inventory "$root/inventory.json" --root $root --sync
python -B tools/portable/test_effect_compare.py
```

- `--quiet-scene` 只在私有副本延后 Q01 环境 H_076 的发射，避免它消耗共享随机数。待测别名仍是原始 EFT。驻留型效果需独立进程，不能用上一项的残留画面或随机消耗验收。
- 原版 `replay.tsv` 首行为时间种子（秒）、CRT 状态、EffectRange 状态。后续每行是任务累计毫秒、系统 tick、两路推进后状态和采样标签（0 表示不截图）。`origin.tsv` 保存镜头目标 X、Y 和特效 Y 偏移；以生成时的 origins.json 为准，不能把不同世界坐标视为相同输入。pose.tsv 只作故障定位。新采集另记 groups.tsv（实测毫秒、原版组内链表偏移、按链表遍历的顶层对象槽号），仅作诊断，不写入回放条件。旧 order.tsv 按对象地址排序，不能证明取数顺序，停止使用。两路状态相同也可能是两个发射器交换了取数顺序，不能靠交换后挑高分来验收。
- VK 从两路初始状态独立计算，按原版任务时钟的相邻差推进，震屏使用记录的系统 tick。原版输出帧、镜头矩阵、逐步随机结果都不回填 VK。校验 rng.tsv 的**每一步**时间、标签和两路状态，缺步骤、观测间隔 ≥34 ms 或状态分叉，后续一律不能通过。状态相等不是对每一次随机调用顺序的独立证明。
- 21 个目标点以实际抵达的模拟帧为准，如目标 1000 ms 对应双方 1004 ms。确认原版任务提前回收才记录 retired.txt，最后一次观测之后的目标点不再要求；中途漏采仍然缺帧。面板按采样标签导航，图上标实测时间。
- 严格分数为全分辨率各像素 RGB 通道逐一取小值求和，除以对应大值之和。等价于 1 减去按信号强度归一化的绝对差。共同黑底不加分，双黑不计；一边有特效另一边全黑计 0。**所有有效采样的最低分 ≥90%** 且记录完整、全程同步才达标。不得缩放、移动、调亮图片或搜索最佳邻帧。原有 10×10 分块指标只供筛查，不替代严格分数。
- 镜头、场景、挂接、缺资源需另验；普通场景背景会抬高分数，不作为黑底严格验收。H_B07_X02_1 在远离 Q01 的网格上原版不显示模型，实景 `--origin 7 48` 可见。用 `--origin 7 235` 在室内上方同一世界坐标整组复拍，原版在 3250 ms 出现模型，但在 2500、3000 ms 仍未出现。这个机位用来定位差异，不代表战斗中必然存在同样的裁剪。不要为匹配远网格而删除 VK 模型。
- **H_B07_X02_1 复测基线**：`--origin -72 218 --offset-y 1 --quiet-scene --sync`，原版和 VK 同坐标，未移动或裁剪结果图。避开高处模型消失的区域和近处大块墙面；个别图边缘的室内结构保留在原图中，VK 无该结构，不计共同背景分。两次独立回放各 235 步，21/21 有效帧，最低分别 91.21%（4003 ms）和 91.14%（4007 ms）。结论是达到阈值，并非完全一致：结尾上沿剪影仍偏黑。
- 粒子的 `Attr_Render_BeforeClump` 决定相对模型的绘制次序，不按文件中粒子和模型的先后硬排。每个对话组先画背景粒子、普通几何、前景粒子，再进入子组，同层保持原先顺序。子组模型需要在父级前景粒子之前提交，不得连带提前子组的叠加贴片。H_423_X01.1 即使没有活动模型也要求前景粒子覆盖圆环；同一记录最低分从 87.03% 提至 99.42%。模型单独使用背面剔除，避免淡入时看到背面叠色；不能改全场角色。继承当前镜头的 CameraObject 应在基础镜头写完后叠加位移，否则后续重置会清掉 WobbleTask。检查同一组 `pose.tsv` 和 `camera.tsv` 的 eye_y，不把原版输出矩阵作为 VK 输入。
- 批量按 4 秒窗口同步时，采集器与场景生成器均传 `--sync`（间隔 5 秒）；其他采样模式保留间隔 7.5 秒。用 `python tools/portable/effect_queue.py --inventory "$root/inventory.json" --progress "$root/progress.csv" --capture "$root/vk/capture.tsv" --output "$root/plan.json"` 生成新批次。已达标、需修复、缺资源不重复排入；将复拍、短时、镜头、持续发射分别分组。不同网格仍共用随机流，必须逐步核对，必要时单独重启。采样失败保留 failure.txt，不转换为墙钟数据；未完整复拍不能覆盖已验收的整组。复拍合格后才按最低有效帧决定结果。
- 嵌套特效须核对子对象队列。原版同一帧新激活的子节点，如果在父节点前面排队，当帧已经轮过，不会再推进一次。采样的 `nested.tsv` 仅记录对象路径、诊断用首任务时间和相对先后，不保存进程地址。回放只读对象顺序，不按诊断时间或画面反调帧；没有该文件的旧记录和正常游戏仍按稳定父子顺序推进。实测 H_B05_X04 在同一父节点下既有 17 ms 也有 0 ms 的子对象，不能一律推迟一帧。H_483_X01.1 的 600 ms 帧是可复用的回归用例。
- 冷加载有时使头两步之间没有空闲区间。`startup.tsv` 记录启动时只读的任务时钟、所属对象和两条随机状态；仅当同一更新末尾两次实读完全一致、步长与实测时钟相符且不跨过采样目标时，才保留首步用于回放。不推算种子、不插帧。任一步间隔 ≥34 ms、随机状态不匹配或漏拍，仍不计入通过。进度表列出首个失同步点或实测最低帧。`effect_progress.py --hef-context` 可在进度表列入下述挂点候选。
- HEF 用 `python tools/portable/effect_hef_context.py --gamedata $gamedata --unpacker $cpkTool --output "$root/hef-context.json"` 复核装备、注灵和 DFF 挂点。96/100 项有静态候选；ZLS-18、ZLS-20、ZLQ-18、ZLQ-20 未找到引用。静态清单本身不能作为 RGB 验收证据。

### 逐帧复拍冷加载特效

- 仅对独立的原版观察副本使用。每次启动重新枚举当前 3840×2160 的副屏，须有非激活窗口、鼠标隔离和独立状态目录。禁止向桌面发送全局输入。无私有帧控支持时仍可用上面的实时时钟模式，不得混用两套记录。
- 生成器在原有参数上加 `--frame-gate`，只在首个提示前到达一次启动检查点；仍用 `--isolate`。设置 `PAL4_COMPARE_FRAME_STEP_MS=17`、`PAL4_COMPARE_FRAME_GATE=1`、`PAL4_COMPARE_FRAME_GATE_CHECKPOINT=1`、`PAL4_COMPARE_FRAME_GATE_STARTUP_REQUEST=4000` 和 `PAL4_COMPARE_ISOLATE_INSTANCE=1`。采样端在 `--record-clock --sync` 后加 `--gate-dir <本次独立状态目录>`。
- 每次许可只运行一次外层更新，按 PID、请求号、回调数、时间读取次数和 held 状态验收；确认时钟停住后实读任务、相机、两个随机状态与图像。丢失回执不重发。震屏任务的系统 tick 独立于 17 ms 仿真时钟。对运行中的 WobbleTask，采集器观察 GOM 更新 run_elapsed 的时刻，记录当时的系统 tick，而非冷加载前的帧入口时刻；无运行中任务时沿用帧入口。不得由输出矩阵反推时刻。原始回执和各项 `credits.json` 可追查；`groups.tsv` 的点分路径是共享队列次序的诊断信息，不参与评分。
- 短时闪现或延迟出现时，生成器**不加** `--sync`，保留 7.5 秒间隔；采样和制表以 `--detail` 替代 `--sync`，补到 6500 ms。两侧同位置、同采样计划，不能拿窗口外、纯黑或缺失的帧充当达标证据。

### 装备特效 HEF：独立挂点对照

用原版自己的装备加载、XML 更新和绘制，不能把 HEF 交给 EFT 播放器。私有观察版构建选项 `-DPAL4_ORIGINAL_HEF_STAGE=ON` 默认关闭，仅对上述 1.1 原版测试副本使用。每次使用新的批次目录和相同 SHA256 的 Effect.cpk、PALWeapon.cpk。示例：

```powershell
python tools/portable/effect_hef_stage.py prepare --root $batch --baseline $baseline --scripts $scripts --stage $n01 --contexts "$root/hef-context.json" DG-04 ZL-01 ZL-06 ZL-30_1
# 按前述后台、隔离、固定帧流程启动私有副本；仅其子进程环境设置如下：
# PAL4_COMPARE_HEF_STAGE 和 PAL4_COMPARE_STATE_DIR 均为 $batch 的绝对路径，启动请求 4000。
python tools/portable/effect_original_sample.py --pid $gamePid --names "$batch/fixture/names.json" --log $loadLog --out "$batch/original" --record-clock --sync --gate-dir $batch
& $capture $gamedata $vertexSpv $fragmentSpv "$batch/order.txt" "$batch/vk" --hef "$batch/original"
python tools/portable/effect_hef_stage.py report --root $batch
```

- `$n01` 是解包的 Q01/N01 场景目录。准备后安装本批次私有 fixture，使用上一节的固定帧检查点和非激活副屏保护，先启动采样器再让私有实例进入 NewGame。200 步预热后确认场地全黑、相机固定，4201 号请求开始第一项。创建跨秒、原版丢帧、相机不符或模型不兼容均中止，不猜种子。
- 每次取候选装备的第一只手，固定围绕真实 DFF 的 `hook_hand` 摆动，隔离一个 HEF 通道，不绘制人物、武器底图及场景。原版记录 `hook_effect` 世界矩阵、刀刃端点、相机和初始时钟；VK 从模型重新读取挂点几何，独立运行同一套战斗粒子/拖尾绘制代码。ZLS-18、ZLS-20、ZLQ-18、ZLQ-20 没有原配引用，使用同族 -11 的兼容模型，并明确标为「非原配」。不代表整场战斗、双手遮挡或配方触发均已验收。
- 每项 96 步，每步 17 ms；预定第 2、5、10、15、22、30、40、51、60、72、84、96 步抓取 800×600 原图。两路 RNG 只用初始记录，不按帧写回。非截图步也检查时钟和随机状态。12 帧按原尺寸 RGB 交并比取最低有效帧，不挑图、不重定位。报告目录可直接传给下节进度表，批次按先旧后新排列。
- PTank 面片的横轴为相机 right 的负向；正向会镜像带纹理和旋转的粒子。带 `Attr_Prt_Is_Billboard` 的 HEF 则使用独立面片集合，每片按自身矩阵、RGBA 和剔除方式提交。两类和独立 EFT 共用绘制准备逻辑，不能将片组当作空 PTank。回归用例见 `game/tests/combat/combat_weapon_hef_original.cpp`、`test_hef_stage.py`、`test_hef_sheets.py`、`test_hef_progress.py`。

#### PC VK 验收记录（2026-12-16）

三批原版记录共 9,600 步；每项 12 个预设时刻都有有效画面，合计 1,200 对。修正后逐项核对最低帧，结果如下：

| 类别 | 修复前 | 修复后 | 本组最低相似度 |
| --- | --- | --- | --- |
| DG 拖尾 25 项 | 25 达标 | 25 达标 | DG-19，85 ms，99.79% |
| PTank 注灵 65 项 | 65 低于 90% | 65 达标 | ZLQ-28_1，680 ms，99.83% |
| Billboard 注灵 10 项 | 10 项拒绝加载，无分数 | 10 达标 | ZL-06，1428 ms，99.94% |

这 75 项修复逐条记录在 [effect-fixes.csv](effect-fixes.csv)，原先正常的 25 项不计作修复。四个无配方引用的变体仍仅代表同类挂点验证。以上均为 PC VK 结果。

## 逐项进度

`docs/runtime/effect-fixes.csv` 用「文件名（含扩展名）＋问题」唯一标识处理记录。同一项可同时有已修复的加载问题和待修复的视觉问题；更改已有记录的状态和证据，不追加同名重复记录。按批次从旧到新合并每个编号的整组 metrics.json，不混用不同批次的帧。历史决策与自动分数独立；新出现未达标的帧仍需复核。

```powershell
python tools/portable/effect_progress.py --inventory "$all/inventory.json" --ledger docs/runtime/effect-fixes.csv --out $report $all $retry $root
```

输出 progress.html（按编号、处理状态和验收结果检索，直达同编号对照）和 UTF-8 progress.csv。清单含 499 个 EFT 和 100 个 HEF，无治具记录的 HEF 只列清单，不计作已验证。采集异常、仅参考、未同步均不得标成 RGB 达标。

## 重点复拍（23 个采样点）

复拍使用新的输出根目录和仅包含待查 EFT 的 inventory.json、order.txt。分别在 VK 采集、原版截图和报告命令末尾加 `--extended`；不要把两次实拍拼成一个序列。默认仍出七组，不会自动将缺失的后期帧算作黑屏。

```powershell
& $capture $gamedata $vertexSpv $fragmentSpv "$root/order.txt" "$root/vk" --extended
python tools/portable/effect_original_sample.py --pid $gamePid --names "$root/fixture/names.json" --log "$copy/mods/loose_file_load.log" --out "$root/original" --extended
python tools/portable/effect_sheets.py --inventory "$root/inventory.json" --root $root --extended
```

- 重新生成原版测试场景。每项播放后等待 7.5 秒，再移动至独立网格；旧版 4.25 秒间隔可能导致后一个特效混入前一个的镜头或发射器。扩展模式加拍 200、400、800 ms，并覆盖 3.0～6.5 秒内的多个时间点。超过该窗口或驻留型效果仍需独立进程复核。
- 若原版只剩一行像素（例如 pick_1），在生成原版测试场景和 VK 采集时同时追加 `--offset-y -35`，另出一份报告。仅改变特效相对注视点的 Y 高度，默认值 1；不是屏幕像素偏移。修复前默认视角 1000 ms 可见高度为 1 / 0 像素，移动后是 17 / 17。D3D9 整数采样中心与 Vulkan 半整数中心不同，现在仅补偿特效管线半个视口像素，默认机位两侧均恢复为 1 像素，不改角色、场景、UI 的全局投影。
- 原版远离地图的黑底可能看不到场景模型。可在生成原版测试场景时追加 `--origin 7 48`，一次仅传一个编号。Q01 实景可能有遮挡、构图及亮度差异，只用来检查是否存在模型，不按整帧 RGB 评判混合。H_460_X01.1 和 H_519_X01.1 在实景 200～300 ms 可见白、红兽形。
- H_XS003 对照 3500、3800、4000、4200 ms 的亮起与消退；时间起点是文件加载事件，首次读纹理耗时不等于特效模拟时间。H_B19_X04.1、H_B20_X02.1 要看 5500、6000 ms，前四秒无画面不等于不绘制。H_B14_X02_J、H_B15_X02_J 等纯镜头不能按黑底判像素，应使用下述战斗场景。
- 采集和战斗通过 EffectGroupRenderer::PrepareFromCamera 使用当前镜头的屏幕方向（-right、up）。Vulkan 投影已翻转 Y，仅用于最终绘制，不再用于粒子在世界空间的朝向。全场景渲染仍可使用未翻转的逻辑相机矩阵。

## 如何判读

- 黑底，镜头距离 250，特效相对注视点 (0, 1, 1)。原版每项独占网格位置，避免持续发射器残留。时间点为 100、300、600、1000、1500、2500、4000 ms。原版从包加载事件计时，timing.json 是开始截图时的实测毫秒，超出 65 ms 则不采纳。VK 按 60 Hz 模拟。不同引擎随机序列、加载到首帧的延迟、特效自身的镜头与变速指令都可能造成偏移。
- sheets 每个编号一张长图；comparison.csv 和 metrics.json 只计算同一编号、同一目标时间且有计时的帧。visible_pairs 是双方同时可见的次数；unilateral 是单边可见次数。rgb_delta 是每 10×10 像素取均值后，各通道绝对差之和除以逐通道较大值之和。vk_rgb_ratio 为原始 RGB 通道总量比，不是物理亮度。peak_ms 为采样中通道总量最大的目标时刻，非动画精确峰值。
- 先区分采集错误、单边可见和同屏外观差异。普通模式的分块指标只用于排查，不自动通过。缺少战斗目标、场景、角色、后处理等条件会影响结果。纯色、特效已结束、时点未覆盖、上下文缺失均不能直接确认为游戏缺陷。

## VK 光晕回归

EffectCullMode 表示要剔除的屏幕绕序，而 Vulkan 在 BACK 剔除模式下要指定保留的正面。二者相反。不要关闭所有剔除或全屏提亮：前者会叠绘双面几何，后者会同时改变不含光晕的内容。特效使用既有的逐层混合配置，不改场景、角色或 UI 管线。

构建 pal4-vulkan-effect-draw-test，传入 atomic_basic 顶点与片段 SPIR-V。GPU 回读覆盖两种绕序：蓝底上保留半透明红色加法层，反向绿色面必须被剔除。普通 alpha、深度写入与遮挡在同一测试中单独校验。实拍复核点：H_019（1000 ms 蓝白光点）、H_065（300 ms 橙色光晕）、H_B19_X02.1（300 ms 中心光柱）、H_102（2500 ms 黄橙色泛光）。H_466_X01（300 ms 火环）作为对照。此测试验证发光几何及叠加，不能据此推断独立全屏 Bloom 后处理的状态。

战斗特效镜头：在基础战斗镜头上执行 CameraObject 后，保留实际生效的姿态，供贴片更新、粒子朝向和距离裁剪使用。没有镜头覆盖时继续跟随基础相机，不借用 UI 或预览镜头。离线测试按设备当前姿态推进，关注 H_TL02.1 与 H_TL06.2，避免静态机位通过但转镜时光晕翻面。单项预览不是整场战斗回放。

### 同步回放发现的偏差

- Dialog 的 CameraStart 在激活实际对象前抽样。粒子构造会重设 CRT，若提前构造会把概率抽样错误地算进新流。独立 EffectSequence 仍按原构造约定初始化；Dialog 通过激活回调逐记录创建。
- 嵌套分支的粒子在同一效果系统中排队，不能把整个子树视为单个晚绘发射器。先推进嵌套任务，再按镜头、早绘粒子（+152）、晚绘粒子（+176）、雷电路径生成处理同组对象，保持各组注册顺序。原版采集器在第一步和采样帧输出带路径的分组记录。对象离队再恢复时按新的注册顺序追加到末尾，不能按旧槽号插回。H_XS009、H_XS011 可复测这种重入；H_XS016 的雷电在首次计时器回卷之前不创建路径，不能因网格为空而预耗 CRT。
- 新录制的 `nested_order.tsv` 保存所有子特效的相对顺序（仅槽位路径，不存地址），`nested.tsv` 仍用于检查父子先后。仅有父子关系不足以确定兄弟分支对随机数、相机的访问次序。H_TM04_3 同次录制只用旧关系时最低 29.10%，按完整队列回放为 97.39%。这是回放条件修正；正常游戏不读取录制文件。
- H_B14_X02 同帧内交接镜头时，只继承已经执行的恢复操作。用两种原版队列顺序独立验收：3536 ms 先恢复再开启时 eye_z = -250，先开启再恢复时为 -246；不将任一值硬编码。H_TL06.2 切镜头后，面向相机的贴片在提交时读取当前视角，模拟状态不再多推进一帧。

- BC3/DXT5 贴图在线性解码路径按最接近的 8 位值恢复透明度插值，保留两个端点和六值模式中的透明/不透明特例。xue2_1 的有效颜色只有约 1～2 级，向下截断会整片丢失。H_095、H_B05_X02.1.1 仍检查所有非双黑像素，不做亮度筛选。
- 439 的原版实测在 103 ms、307 ms 均为 +152 链表中槽 1、+176 链表中槽 0。与 QueueObject（6302B0）、UpdateObjectGroups 和 DialogObject::ActivateEffects 一致：第 9 字节非零的发射器先推进，同组按 ObjectList 入队次序。H_095 分别为槽 1、12，H_B05_X01.1 是同组槽 0、1。子镜头仍独立按内联树的相对次序处理。
- 广告牌不能统一放到最前或最后。按 EffectSystemObjectFConfig 保留的第 8 字节（Attr_Render_Last，缺省 1）区分：早绘的灯光要透过模型材质（H_068、H_069），晚绘的光环在本层前景粒子之后（EFF24）。父层前景粒子也应叠在子层模型之上，不能一并提前子层的拖带和粒子。
- 光柱先于半透明球壳合成（H_064）；拖带读取与广告牌同样的早绘/晚绘标志（H_201），不再笼统按文档中各类物件的穿插顺序提交。
- VK 的特效网格与 ClumpObject 共用 D3D9 像素中心补偿，模型绘制后恢复普通角色的投影。H_008 的原图最低相似度从 89.71% 到 99.75%，H_B07_X02_1 近场 21 帧最低 94.11%。不在导出后平移图片。
- PTank 的 V 方向和粒子旋转需按屏幕向下的贴图坐标解释。点朝向的集合平面在非固定上轴分支使用 right = Y × at，再以 up = at × right 构造基向量（原版 64368C～64370B），不再单独取反旋转角。固定上轴分支仍使用 at × up，普通广告牌不变。原版与 VK 分别对照粒子的年龄、速度、位置和最终绘制矩阵，可以区分模拟不同和背面裁剪错误。H_B07_X02_1 的旋转任务输入先给角度，后给位移，不能反用。
- ClumpObject 的实例矩阵替换而非叠加 DFF 的根矩阵。原生模型的绘制调色板也要从单位根开始，否则连根节点的绑定平移都会被按实例倍率放大。H_B07_X02_1 在 3250 ms 可以观察这一点。
- 父子镜头以实际启用顺序合成。较晚启用的绝对镜头覆盖早先的震屏，反向则保留后来才启动的震屏。H_TY06_3.1 在 107 ms 的 Y 偏差从 6.43 消除，同轮记录 12 个有效帧最低从 67.78% 到 99.31%；H_TM06.2 需要保留 900 ms 后的震屏。前者首步来自同次采集的 startup.tsv，不通过插值或姿态回填恢复。
- HW_102：原版入帧时基是 timeGetTime，而 WobbleTask 在回调内读取 GetTickCount。若工具睡过入帧边界，即使两路 RNG 相同，晚一个系统时钟刻度也会累积成镜头误差。只对含 WobbleTask 的私有脚本在累积到 12 ms 后限时紧密观测入帧边界（每步最多 8 ms），采集器保留最早读数；不得以回调退出后的 1 ms 空转覆盖它。admission.tsv 写入入帧时间、采到的系统时钟和是否直接观察到边界，pose.tsv 仅用于核对，不向 VK 注入姿态。
- H_102 的震屏在相位计算的两次乘法后分别按单精度舍入。嵌套相机保存的是上一帧的姿态，不应再叠加本帧队列中的抖动。用 --effect-recovery 验证回收后的镜头。
- H_145：对象列表最前的子特效也会消费共享的 CRT 随机数。父层 +152 先行粒子需先于嵌套分支的普通发射器，保留其他槽位及无粒子分支次序。仅看步末随机状态会漏掉取数顺序错误：306 ms 修正前后步末一致，烟雾相似度从 62.54% 变为 99.40%。M_012 的纯光源子层不能一起移位。
- 动态拖尾每段四角的 Alpha 不是两两相同。原版 0x649d11 的第四顶点复用首边 Alpha，实拍末段是 7/7/2/7，第三点仍取下一段余寿。H_TL01.2 的末段 14 × 0.092 / 2 = 0.644，原版实际写入 0，不是 1。按整数截断而非四舍五入，用 dynamic_strip_visual_render_tests 检查四角和临界值。H_145 原记录最低 99.68%，H_TL01.2 两次独立记录最低 91.06%、96.26%。
- H_B20_X01.1：嵌套光柱需在半透明冰晶之前合成，否则会被深度遮住。连续的模型按相对镜头距离由远到近、同距稳定排序，不能跨过其他精灵或另一个播放实例。在父子合成中先绘光斑，再绘光柱；H_B05_X04 保留父层烟雾的遮罩。
- H_102 的动态拖尾在远处坐标 4858.68 附近，单精度减去 0.0001 仍等于自身。原版的包含等号比较保留这些静止段，段数参与纹理 U 坐标分配。用 dynamic_strip_visual_update_tests 同时覆盖近坐标运动阈值和远坐标静止采样。

### 纯镜头单独核对

两侧都没有独立画面、VK 采样帧三角形数为零且有镜头对象时，报告会尝试核对 `pose.tsv` 与 `camera.tsv`。必须每一步的时刻和两个随机状态都匹配；缺行、多行、乱序、无穷或零方向不计算。输出眼点和归一化前向向量各自的最大分量差（分别为世界坐标单位、无量纲）。这不是带场景的画面对照，不验证视野角、滚转或遮挡，也不把双黑当作 RGB 达标。

- CA49、H_B14_X01_J：启动新相机会重新加入 +68 队尾。旧相机仍运行的几步内，先前槽号不能决定哪个相机覆盖另一个。用 `--effect-recovery` 检查切换的第一段。
- CA47：闭合轨迹的控制点来自最多十个结点的周期系统。通过独立单位脉冲验证，超过十个结点时取偏移 -4 到 +5；按全长求精确插值反而会使第一步眼点偏离。十点以下仍按实际结点数求解。

### M01 战斗场景逐帧复核

实景验证与独立黑底验证分列。保留 38 项独立镜头无几何的历史事实，不把双黑视为通过，也不把另 4 项的两次验收重复计入 599 项总数。进度页按文件去重，以实景复核结果优先。

1. 核对两端 `PALWorld/CombatWorld/M01.cpk`（本轮 SHA256 `7CA3800E6C8D5646F14029259502C6BB73745B7D666BFFC56BC6F7970925B18B`），解包到新的私有目录。原版在 Q01/N01 脚本宿主里载入原始 M01 BSP、光照配置和 38 张 DDS，不画宿主的装饰、角色和环境粒子。M01 本身无额外景物 DFF、天空或水层。VK 从 CombatWorld 包加载原场景，使用实际特效相机、真实场景深度和战斗背景渲染，不传入原版镜头矩阵和参考像素。场景仅作为共同的可见参照，并不重演具体战斗。
2. `$batch` 是新的批次目录，`$n01` 是原始解包 Q01/N01，`$m01` 是包含 M01.bsp 的目录。按上文的非激活副屏和固定帧检查点启动，脚本每次重载场地，保留门控回执、相机、时间与两路随机轨迹。切回其他测试时勿复用这组私有场景覆盖。
3. 录制后用隐藏的 PC VK 采集入口回放。每个镜头最多采样 21 个点，任务提前退场则只计原版最后一次有效更新之前的目标；丢帧、非同步、纯黑、无有效相机或镜头中混入特效几何不能作为严格镜头通过证据。对 H_094、H_213、M_011、OM03 额外保存两端各自出招前的无特效帧。按通道把相对背景增加、减少的量分别取交并比，两个方向合计分子与分母后相除，净变化和全帧的最低相似度都须达到 90%。无背景变化不加分；预设时刻全无特效信号不通过。

```powershell
python tools/portable/effect_original_fixture.py --baseline $baseline --scripts $scripts --order "$batch/order.txt" --out "$batch/fixture" --stage $n01 --battle-stage $m01 --quiet-scene --sync --isolate --frame-gate
# 安装 fixture 到私有副本，后台启动，启动请求号 4000，状态目录等于 $batch；采样器就绪后再进入 NewGame
python tools/portable/effect_original_sample.py --pid $gamePid --names "$batch/fixture/names.json" --log $loadLog --out "$batch/original" --record-clock --sync --gate-dir $batch
& $capture $gamedata $vertexSpv $fragmentSpv "$batch/order.txt" "$batch/vk" --replay "$batch/original" --battle-m01
python tools/portable/effect_scene_comparison.py --root $batch
```

将上述目录追加给 `effect_progress.py` 后生成 `scenes.html`、`scenes.csv` 和总表，点编号默认进入最低帧。更新对照时不要把对照目录作为无场景的独立特效批次重算。

2026-12-16 实测：三次非激活采集，9,298 个同步更新，828 对 800×600 实景图，42 项达标。38 项纯镜头共 744 对，最低 CA49（102 ms）94.46%。4 项有独立几何的特效共 84 对，全帧最低 98.32%，净变化最低 OM03（3910 ms）90.34%。7 个任务提前结束：CA1、CA2、CA3、CA4、CA5、CA46、H_B15_X02_J。未为这轮分数修改游戏渲染参数。逐项见 [验收台账](effect-fixes.csv)。

### 极暗帧和纹理精度

- 使用一张合成 BC3 色块表作独立校准，不从游戏截图调阈值。每块 4×4，共 65,536 块，解码的 1,048,576 个像素与参考硬件逐字节一致。遍历 256×256 个透明度端点组合，重复写入索引 0～7；RGB565 分量覆盖全部 5/6 位端点和四个索引。参考 PC 上用硬件 D3D11 BC3_UNORM Load 读出至 RGBA8_UNORM。原始 DDS 与其 mip 不改，CPU 解码路径使用同一固定点调色板。该校准描述的是参考机的结果，并非声称不同 GPU 的 BC 解码均逐位相同。
- 5 位端点插值用 `(2a+b)*22/8`（先插值再截断），6 位分量扩展后权重 321/1024；两种 Alpha 表自近端至远端采用 289、578、892 或 385、770，分母 2048，另一半交换端点。测试覆盖两个 24 位索引段以及短表的 0、255。不要把整个 fragment 或叠加结果提前取整，会让多项淡出帧反而失真。
- H_B16_X03 原记录 903 ms 的 5 个红通道值为 1 的像素消失，两端均黑，不计分；954、1005、1056、1107 ms 仍有效且逐字节相同。H_TY02_3.1 应使用 `--detail` 检查至 6500 ms，原 5100 ms 的 89.31% 已逐字节一致，最低帧移至 6001 ms（91.81%）。仍使用原记录、原尺寸和同一评分公式。

## 原先无法采集的 15 项 EFT

运行 `pal4-vulkan-effect-camera-contract VERT_SPV FRAG_SPV GAME_DATA --effect-recovery`，验证原包可通过预检、播放及回收，并验证 CA47 的镜头位置连续变化。再以同一顺序文件重跑截图，不把“能加载”当作“外观一致”。

- H_190、H_191、H_460_X01.1、H_519_X01.1、H_B12_X01_4、H_B12_X03_2、H_TH04_2、H_TY06_3.1、H_XS003：嵌套播放、暂停、停止任务共用 EffectObject 播放接口。预检和执行均须允许 PauseEffectTask。
- CA47：使用 CameraObject 的位置轨迹，未启用自动朝向。纯镜头任务不提交可见几何，不能按黑屏判失败。自动朝向仍不在支持范围内。
- H_B07_X02_1：模型引用 443_1.1，数字后缀属于纹理名称。只去除末尾 .dds 或 .png，按原有优先级加载。
- H_215～H_218：本轮原包没有对应的 JL_Z01～JL_Z04.dff，原版 28 个采样点均为空。仅在单一模型、单一 ShowobjTask 且模型文件确实不存在时，按空显示对象结束；采集工具记录缺失路径。不得推广到材质缺失、解析错误或组合效果，不应把空样本列为模型还原成功。
