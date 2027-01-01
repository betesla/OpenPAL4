# PAL4Mods → VK：作者作品移植

目标是玩家可以使用的完整作品。**签包、计划解析、读取数据库、进入战斗和原作功能验收是不同的结果。** 指定的老版 DLL 不会被加载；原作版本号说明来源，移植构建由自己的密钥签发，不代表原作者签发或授权再发布。原版素材、原作包、外部块、存档及私钥只存在于本地隔离目录。

- [真实游戏复验记录与未通过项](VERIFY.md)
- [全量台账](COVERAGE.md)：普通和玩法分别按 ID 计数。目录和更新清单来自 [来源快照](sources.json)，普通项以作者登记公钥验证更新清单；来源暂不可用的两项仍列出，不能签作已验证移植。
- [玩法三库](gameplays/README.md) · [附带资源、依赖和攻略的作品](gameplays/EXTRA.md) · [历史五作的版本差异](legacy_ports/README.md)。
- [规则、进度和输入接口](CONTRACTS.md) · [Android 真实游戏驱动](../ports/android_game/README.md) · [最终目标](../../../docs/architecture/最终目标.md)。

## 生成与安装

使用独立 worktree 和外部新目录。`$hostExe` 是带相同 MOD 能力的 VK host，`$base` 提供已签名的官方包和信任清单，`$key` 是移植者自己的私钥。`$suites`、`$extra`、`$docs` 分别为上面两份玩法说明生成的三库、混合、文档批次根目录；都不指向原始 RW 包。`$dist` 和 `$profiles` 是新的私有输出目录。

~~~powershell
$t = "tools/mods/library"
# 仅在刷新来源时执行，先比较再更新快照，不覆盖已核对的版本。
python -B "$t/upstream.py" $newMetadataCache $newSnapshot --retain-unavailable
# SDK 支持从解包目录的 tools/ 构建。使用 --sdk 指定它，不要改引擎。
python -B "$t/assemble.py" build --host $hostExe --key $key --suites $suites --extra $extra --documents $docs --sdk $sdkTools --out $dist
python -B "$t/coverage.py" $dist --check
python -B "$t/tests/matrix.py" --host $hostExe --base $base --dist $dist --out $profiles
python -B "$t/tests/daoanlan_playback.py" --host $hostExe --profile "$profiles/playback"
~~~

附带完整图形、动作、特效或独立脚本的归档版使用可重复的 `--additional <转换批次目录>`，服装工程使用 `--outfits <六包转换目录>`。来源需与本地登记快照完全匹配；同一 ID 的资源完整版替代三库工程，不产生第二份记录。继承其他作者资源的作品在签名的 `origin.assetSource` 中保留母版署名、来源、作者公钥及清单摘要。所有输出必须交给具备对应能力的宿主验证，不能将新包复制到不支持的旧版宿主后算成已移植。

只迭代少量项目时，`assemble.py build --only <ID> …` 仅签发列出的项目，仍须提供它们的真实转换输入。请同时列出需要的依赖和分卷，在新的私有目录构建。定向构建可用 `tests/matrix.py --individual-only` 只检查本次的单作及前置，回执明确标识范围，不生成冲突回退证明。首次建立完整目录或更换宿主时不带 `--only`。同一宿主下可用下文的增量升级重建完整目录，再跑全矩阵。

单独复用 `assemble.py profile --host … --base … --dist … --out … <id> …`。它会重新核验每包哈希和签名内的来源，将本次依赖的块复制到配置目录同级的 `store/`，经宿主 plan 和 apply 生成活动锁。不要复制 RW 的 DLL、发布者私钥或旧信任清单。目录作者、原清单署名与移植签名身份分开。互斥玩法拒绝切换，旧有效锁须原样保留。附加特效依赖用无方法的接口组合，只需任一兼容母版，不能单独冒充有效玩法。

### 可选的完整作品批次

同一次 `assemble.py build` 可叠加下列输入。目录只读，原包、散块、缓存、开发私钥和测试存档放在独立树外。不要把本机路径写进玩家的配置。离线工作时将作者 PAL4Mods 工具目录追加到 `PYTHONPATH`（保留既有的 Python 依赖），设置 `PAL4_MOD_HOST` 为本次冻结的 CLI。验证 P8 输入时只使用该 CLI，不从来源回执执行程序。

| 参数 | 本地输入和验证 |
| --- | --- |
| `--installed` | 已安装 PAL4Mods 的 `packages/`。读原作者签名、固定清单及每个成员，转换 37 个 CS 文本模块和道安澜的 804 条对白映射。运行 `python -B tests/dialogue_catalog.py <packages>` 复核脚本文字、署名简称、匿名人名及相邻句路由。该检查不代表游戏中已听到声音。 |
| `--textures` | 岚映星辰角色贴图两卷，共用去重块，同一作者的两个卷仍各自是可管理项目。 |
| `--actorfx` | [服装、皮肤和动态缓存](actorfx/README.md)，含独立组件、互斥外观及实际资源归属检查。 |
| `--adaptive`、`--viewport` | 自适应高清图集和两套独立的 16:9 界面转换。不能把一套布局复制到另一套；`tests/viewport_projects.py` 核对 17 页几何差异。 |
| `--companion`、`--timeline` | 玄霄入队的角色、技能与装备数据，以及独立战斗规则、镜头、动作和提示。需分别实测场景与战斗。 |
| `--feast` | [花间宴](feast_port/README.md) 的私有项目。只用本机已安装并核实的作者素材，不下载或提交音频，保留原署名。 |
| `--flight`、`--dream` | [御剑](flight/README.md)、[梦境与第一人称](dream_port/README.md) 的私有可编辑工程。作者原版号存入 `origin.version`，已发布过 VK 版的工程沿用独立的移植版本序列；不允许降级或混淆原签名。 |

`tests/matrix.py` 从包依赖和接口需求构建测试配置。选择的候选仍须经过真实宿主对签名、版本、冲突、资源所有权与活动锁的验证。单个目录 ID 的成功不等于其全部素材、剧情分支和设备均已验收。

## 如何复验

- 用 `tools/mods/ports/p8/freeze.py freeze --abi x86_64` 封存 PC player、bridge、host、Android APK、Android CLI、SDK、生成绑定和实际函数目录。默认 ABI 仍是 arm64-v8a。重编引擎或更换任何绑定后重新封存，之后再用封存工具包打包。
- PC 测试以 `tools/mods/ports/p10/replay.py --frames 0` 走原始 M01 输入；Android 走 `tools/mods/ports/android_game/replay.py --route`，两端传同一个 profile 和私有 10600 存档。`tests/compare_battle.py --pc … --android … --profile …` 校验活动锁、战前战后、原生敌人、倍率、胜利和回场。可叠加 `--reference <历史原版事件文件>` 或 `--rate 1.5 --guaranteed-drops`。只验证这一次遭遇，不能推断全部技能、支线或全流程。
- `tests/pacing.py` 运行真实新游戏，检查同一段文本以及长按/松开。`tests/daoanlan_playback.py` 是 CLI 层的服务与热挂载检查，不能替代真实对白、不同移动方式和触控。
- 验收原作还需按其默认值、全档设置、键鼠/手柄/触控、异常退出、与同类包共存、禁用、回读及重挂逐项记录。不得把通用能力或旧版五作替代新版原作。

### 顺序实战回归

`tests/encounters.py` 只消费上述有怪物源表的转换批次，每次启动一个游戏。它核对源版本和署名、签名包摘要、实际加载锁、初始私有分支的 DAT、2501 的原作 HP、胜利和回场。Android 还逐项比较 PC 的队员、背包、经验、钱及倍率。未成功的项目保留 stderr 和场景日志；同名测试目录不能复用。

~~~powershell
$argsBattle = @("--profiles",$profiles,"--dist",$dist,"--slot",$slot,"--data",$gameData,
                "--seal",$seal,"--projects",$suites,$extra)
python -B "$t/tests/encounters.py" @argsBattle --exe $player --out $pcEvidence
python -B "$t/tests/encounters.py" @argsBattle --android --adb $adb --serial $serial --avd $avd --ui $ui --instrument-apk $testApk --desktop $pcEvidence --out $androidEvidence
~~~

通过 `--only <id> ...` 缩小范围。扩展批次按合成顺序追加到 `--projects`。启动方式与单例驱动相同，Android 仅可重启带身份标记的专用测试应用；不得用于手机或玩家进度。高难版失败要区分真实战败、超时、丢失资源、应用异常及两端结果不一致，不调整战斗规则来换取胜利。

### 检查同源升级和 Android 原生解析

同一个作者版本的来源身份和 VK 修订版分别记录。步履的多网格拓扑修正属于 VK 0.1.5（源 0.1.4）；同一轮经校验的三张纹理修改涉及基础包和梨雪，两者均为 VK 0.2.4（源均为 0.2.3），必须一起更新并同步锁定依赖。不要删除旧包来绕过“同版不同内容”拒绝。上游换版时应另做来源审计，不把该用例当作任意升级规则。

~~~powershell
python -B "$t/tests/upgrade_catalog.py" --before $oldDist --after $dist --base $base --host $hostExe --out "$lab/upgrade" --ids beifeng7p.motion beifeng7p.lm107_pearsnow
python -B "$t/tests/android_catalog.py" --seal $seal --profiles $profiles --dist $dist --adb $adb --serial $serial --avd $avd --out "$lab/abi-plan"
~~~

第一条命令检查同一来源快照上的变化，用独立 PC 管理器执行实际安装、激活、升级和两次回退，核实历史安装代及签名包字节。第二条只在带标记的 x86_64 模拟器执行同一封存的 Android CLI，从封存 APK 取 C++ 库。每项和常用组合独立重算，比较整个图、锁摘要及所需外部块；外部媒体本身不随该检查传输。输出的 run.json 保存唯一临时目录，保留原始输出。两者都不表示玩家已看到内容或能正常游玩。

### 重建、升级与回退

`assemble.py` 产出的是候选版本。用同一作者目录重建时，SDK 变化可能让包内的开发声明变化，即使剧情、资源和运行代码都没有变。发布前用上一个可用目录对照，不允许拿相同版本替换不同内容。两个目录均保留；用第三个新目录作为本轮安装和复测来源。

~~~powershell
python -B "$t/stabilize.py" --host $hostExe --before $previous --candidate $candidate --out $dist
python -B "$t/tests/upgrade_catalog.py" --host $hostExe --before $previous --after $dist --base $base --out $upgrade --ids beifeng7p.motion beifeng7p.lm107_pearsnow
python -B "$t/tests/matrix.py" --host $hostExe --base $base --dist $dist --out $profiles
python -B "$t/tests/android_catalog.py" --seal $seal --dist $dist --profiles $profiles --out $check --adb $adb --serial $serial --avd $avd
python -B "$t/tests/ledger.py" --seal $seal --dist $dist --profiles $profiles --android-catalog $check --out $report
~~~

`stabilize.py` 用本轮宿主校验两份签名。仅当除了 SDK 自带的 `sdk/pal4.h` 和 `sdk/pal4.d.ts` 外所有成员逐字节相同、且版本不变，才沿用此前**完整的已签名文件**，不重新拼包。其他内容变化必须升版。流式块用独立副本，不能跨目录硬链接。上述升级测试针对同一上游版本的 VK 移植修订，会确认安装不会提前改动运行代，再核对新旧两次切换。要验证这一组在游戏中的实际行为仍需另跑角色路线。

只更新已有作品时，可把定向构建接回完整目录。例如，仅改动独立的 `beifeng7p.dance_stage`：

~~~powershell
python -B "$t/assemble.py" build --host $hostExe --key $key --sdk $sdkTools --feast $feast --only beifeng7p.dance_stage --out $delta
python -B "$t/stabilize.py" --host $hostExe --before $previous --candidate $delta --replace beifeng7p.dance_stage --out $dist
~~~

`--replace` 必须与候选 ID 集合完全一致，不能增项、重名或跨宿主。未列出的包逐个验签并按原字节复制；只复制本次签名描述符引用的块，按摘要校验和去重。不要用局部目录覆盖上一版。再跑上面的升级、回退、全量解析和双端实测，包括受影响的依赖方。

`ledger.py` 的 `samePlan` 只统计两端原生解析器产出相同签名锁的作品数。若传入转换批次 `--projects ...` 和一组或多组 `--batch <PC> <AVD>`，会重读每次真实战斗的事件、引擎身份、源存档、规则、怪物 HP、胜利和回场，逐项计入 `sameEncounter`，不代表完整战役通关。没有事件的项目不计。

对有时限复生技能的 M01 路线，给 `tests/compare_battle.py` 增加 `--revival-writer 17794`（传入该战局的实际写入技能 ID）。除双端战斗结果外，另验同一敌人的标记清除、通知、重建写回、满精恢复、继续行动、后续无标记死亡、胜利和回场。仅适用于预期一次满精复生的战局，不适用于半精复生或常驻技能。

每对实战批次还需要各自完整的 `results.jsonl`。失败或战败记录单列在 `unsuccessfulAttempts`，不能抬高 `sameEncounter`。战败须另有原生游戏结束状态和战斗结果作为依据，缺行、重复、换序或来源不符拒绝汇总。重试独立保留，禁止把两次尝试的单端成功拼成一次通过。

附加规则或素材包可给 `encounters.py` 传可重复的 `--addon <ID>`，不用 `--only` 时只跑这些附加包。给 `ledger.py` 传相同的 `--addon` 和实际成对批次。只接受一个有怪物表的父包和一个在锁内实际占用资源的附加包；核对双方签包摘要、父包锁身份和存档分支。`sameAddonEncounter` 只统计附加包同场实测，不能增加独立玩法数量，也不保证某项技能、掉落或素材在该战斗中触发。实际改变仍须在同父包的开关对照中核验。

### 真实出战队列和状态条

[顺序驱动](tests/party/run.py) 的 `four`、`three` 共用同一份四人队伍，分别选择四人和三人首发；`timeline` 用同一份四人档进入导演；`skip` 单人原档实际按键确认跳过。见 [状态判据](tests/party/proof.py)。还可分别选取消跳过、手控、退出导演、战中延迟切换等路线。输出目录和存档必须在工程外。

~~~powershell
python -B "$t/tests/party/fixture.py" $slot "$lab/four-slot"
$env:PAL4_PRIVATE_FOUR_SLOT = "$lab/four-slot/0.dat"
python -B "$t/tests/party/test_party.py"
$party = @("--seal",$seal,"--profiles",$profiles,"--dist",$dist,"--single",$slot,"--four",$env:PAL4_PRIVATE_FOUR_SLOT,"--data",$gameData)
python -B "$t/tests/party/run.py" check @party
python -B "$t/tests/party/run.py" pc @party --out "$lab/desktop"
python -B "$t/tests/party/run.py" android @party --out "$lab/device" --desktop "$lab/desktop" --ui $ui --instrument-apk $testApk --adb $adb --serial $serial --avd $avd
~~~

夹具限定在同一份 M01 测试槽的六个入队字节，核对改前改后的摘要；不改角色属性、等级、装备、道具或剧情进度。不能代替自然流程集齐队伍的验证。每次以全新的私有存档启动，验证活动锁、战斗里的模型动画、行动进度、实际出场、队伍和原生结算。候补也会出现在注册表中，不能据此认定其上场。即使 PC 失败，仍采集对应安卓证据；缺少配对结果就不判通过。

### 额外离线声音库

`assemble.py build --sound-bank <已签原始 ZIP>` 可选。来源已核实时沿用登记表。若仍为 unverified，可在同一命令添加 `--sound-metadata DIR`，由本地目录提供已锁定的 catalog.json 和 author-dbqw.json，以及 dbqw.sound_balance.feed.json 和 dbqw.sound_balance.feed.sig（原始 update.json 和 64 字节签名，仅改文件名不改内容），不联网、不覆盖 sources.json。使用 `--only dbqw.sound_balance` 可单独构建。无有效清单时明确拒绝，不能把本机原版音轨冒充作者版本。核对 ZIP 和原作者清单、逐成员校验后，为每个原路径建立流式描述符，按 4 MiB 分块并去重。可移植格式的文件数上限由 4096 提升至 8192；64 MiB 包上限仍计入头、路径和签名，不因小媒体文件多就扩大驻留预算。`tests/test_sound_bank.py` 仅验证格式、分块、预算及拒绝行为，不是声音库已移植的凭据。

若只取得本地原版 ZIP，先从本目录执行 `python -B -m converters.voice_source dbqw.voice_embed --catalog DIR --zip ARCHIVE`（也可换成 dbqw.sound_balance；可加 `--feed-dir DIR` 验证发布清单）。工具以登记表固定的两级目录和 P256 作者公钥验证包内 mod.sig 与逐个签名成员；文件名、大小或同名其他作品不是凭据。没有签名发布清单时仅报告原包内部签名，verifiedRelease=false；任何检查均不等同于完成转制。NPC 1.0.9 的 1860 条台词路由结构尚无已验证样本；不能用支线 792 段、音量包或本机原版代替，不提供假导入。需要原作签名映射与匹配素材后再按实际格式对接 vk.voice.route@1。
