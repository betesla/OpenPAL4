# 北风7P 已发布 MOD → VK：用真实作品检验接口

> 当前：[P7 通用创作接口、验收与复跑](P7.md) · [五作移植复盘](P6-gap-review.md)。使用 TypeScript / Wasm 作品包；Android 不需要在 APK 内登记作者的试玩入口。

> 历史：[P5 共享引擎接口与复验](P5.md)。包括原事件接管、临时遭遇、选角和分层消费、声音、视图、显示能力；下文的限制是 P3 的历史状态。

> 以下保留 P3 首轮基线。后续 [P4 作品分片、场景新增、剧情与可视化调试](P4.md) 已改进这些机制；不要再用旧舞台覆盖原角色，或把旧整模块 CSB 当成新补丁。下列首轮复跑需使用对应提交 `03cfb87ce` 的转换工具。

**结论：跨平台装包、组合、失败保护和部分函数干预已经可用。最影响创作的不是找不到函数，而是没法安全地新增内容、让两个作品共存、在剧情等待后恢复执行。** 因此不建议下一轮只追求增加可替换函数数目。

在独立工作树，以 `243c8e305` 的 P3 引擎和原有管理器为基线。没有为作品加引擎分支、改原游戏数据、载入 RW DLL 或发布新版本。[catalog.py](catalog.py) 从作者仓库 `host-v2@007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22` 逐项比对作者目录和更新源的 ID、作者、版本及大小，[快照](sources.json) 另记发行摘要。13 项是这个作者源的范围，不是[全社区 44 项](../../../docs/architecture/VK-MOD作品覆盖与验收矩阵.md)。核对目录不等于下载或验签了所有发行文件。

## 逐件判定

4 项沿用 VK 主路径，1 项缺宿主，8 项提取了具体功能做实验。后者产生 **12 个本地扩展**（舞台另包、服装四包），加 `pal4.base` 共 **13 个签名包**，不是 13 个完整移植版。各作品 ID 沿用矩阵。

| 作品 | 已验证的上限 | 未验证或缺少的能力 |
|---|---|---|
| M01 CS 文本脚本 1.3.2 | `classic.xuliang` 从原档定位 M19.func2001，仅改虚凉对手 2573→2726。签包、读取摘要及 VK 原生解释器两路差分通过：216 次服务、36 条语音，只有该参数改变，161200 不重入。 | 真实 161100 档由 Q05P 进入 M19/1 并请求对白，限时内**未进入战斗**。解释器使用服务回执桩。不是 37 份 CS 的运行时，仍须整份 CSB 覆盖。 |
| M02 对白音量 1.3.0 | `classic.voice` 复用原有增益，设置/UI/服务 80→75→80→0→100→80；同签名换版、回退、恢复和 PC 同帧对照通过。 | 上限 100% 而不是 300%；未实听、未验手机触控。 |
| M03 SDL 手柄 1.3.0 | 沿用 VK 双杆、热插拔、战斗控制和俯仰保护。 | 对照源码及构建选项；未接实体手柄扫设备。源码清单 1.3.1，不当作已发行。 |
| M04 画质增强和抗锯齿 1.4.0 | 沿用 VK AF、设备协商及 1/2/4 倍采样。 | 不是 8× 或视频按宽裁切的等价实现。 |
| M05 SteamVR 第三人称 1.3.0 | 缺 XR 宿主，不生成占位包。 | 头姿、每眼目标、提交和大屏切换均需平台适配，普通相机 Hook 不够。 |
| M06 宽屏与 HUD 1.3.4 | 沿用 VK 视口换算与原版 UI 的响应式锚点。 | 未实现逐组件参数；原版布局能自适应，不代表 MOD 面板自动避让。 |
| M07 色关：帐里人 0.1.6 | `local.dreamtrial` 验证 99 酒与酒关通过分支、62 条对白与配音引用、2586 胜负路径。 | 签包后的服务测试，不是自动接管酒关。缺私有场景、数据库增量、战后恢复和音画等待。 |
| M08 山海行 · 御剑飞行 1.0.1 | `port.beifeng7p.swordflight` 在真实 M13→Q04/Q04C 改航速及图标弧线。两路均只入队一次；地图状态采样 254→102（含提示，非性能指标）。 | 仍为二维世界地图，不是三维飞行或自由驾驶。 |
| M09 倚栏歌榭 · 花间宴 1.2.9 | `local.feast` 与 `local.feaststage` 验证 160 造型的去重、入选、计费、拒绝、打赏、5 组动作与机位及 10 个面板动作。规则参考 1.2.9，资源使用本地验签的 **1.2.8** 分包。 | 未验 1.2.9 完整资源，未进入实景演出、未扣真实钱包、没有音乐。舞台借用 106 的五个原动作槽，会影响其他场景，不能用于正常游玩。 |
| M10 第一人称 · 随身视角 0.4.9 | `port.beifeng7p.first_person` 改真实跟随相机眼位与视场。45 帧命中 318 次；同进程停用后无命中，重挂后又命中 48 次。 | 不是头骨精确锚点，缺局部隐藏、自主鼠标捕获、剧情切换，近墙取景仍可能被遮挡。 |
| M11 平行时空 0.4.0 | `lab.parallel` 从发行包抽取容量、身份、成员与聊天校验，31 个输入与原 Node 结果相同；拒绝未授权配置。另测已有 VK 本地回环，同图→异图→重连绘制数 2→1→2。 | 服务没有自动接到联机传输。未做公网、HyperDHT、RW 互通、手机联机或角色实体同步。 |
| M12 柳梦璃 · 霁月流萤 0.1.32 | 按发行摘要转换 90 ANM、8 DFF、24 PNG。106/107 各自原版、启用、停用共 6 次冷启动；探索、战斗待机、攻击与结算均有记录。 | 未逐段播放所有动作或特殊剧情模型。攻击粒子不作逐像素相等断言。 |
| M13 修复重开游戏无声 1.0.0 | 沿用 VK 临时暂停与持久音量分离，不重复 Hook。 | 源码路径对照，不恢复历史已存零值，未做真实音频设备矩阵。 |

实现与复验细节：[脚本、声音与内建能力](classic/README.md) · [事件与舞台](events/README.md) · [相机和地图](view/README.md) · [角色资源](outfit/README.md) · [联机规则](parallel.py)。

## 比单包更重要的组合结果

- **安装 ≠ 启用 ≠ 命中。** 13 包共存。舞台与服装争用 106 的 7 个资源键，管理器拒绝激活，前一配置不变。显式停用 `local.feaststage`，保留选角逻辑后，11 个扩展与基础包同时激活。M01 真实场景同一把锁下记录 319 次相机命中、15 次角色读取，包含 106 新模型；并非其他 9 个扩展的所有服务也执行了。
- **PC 与 Android 的共同部分。** Windows 宿主与 Android API 35 x86_64 独立模拟器对同一批包比较 7 份完整计划和 11 次会话结果，包括不存在的包、失败后原代保留、停用和恢复。计划及锁一致。只验证 Android 原生宿主，不外推到 ARM 真机、APK 界面、画面或音频。
- **可逆性。** 新服装对旧 `demo.swim` 有 122 个冲突。脚本一次提交 122 条显式选择并核对所有者，不是 UI 自动处理。106/107 战斗待机分别变化 11986/9742 像素，停用后两者探索和待机对基线差异均为 0，随机数及结算一致。107 也会预载 106，验收必须逐键对锁，不能假设全归领队。
- **视觉回归独立于签包。** 基准组合保留 `classic.voice` 1.0.0：800×600 右上角“重设对白”被原版头像遮挡。用 [layout.py](classic/layout.py) 独立生成同签名 1.0.1，移到左上，在同档第 45 帧人工核对三个按钮均可见，已验证回退和恢复。新布局不混入上述跨端基准。截图摘要只能证明画面变化与证据完整，不能证明可点击。

## 按真实阻塞优先改什么

| 优先 | 通用能力 | 下一次验收标准 |
|---|---|---|
| 1 | **作品级事务和有作用域的新增资源**。一份清单统管多个分片、整族选择、按场景/实例注册新动作，不抢原动作槽。 | 64 MiB 单包限制下四包表现为一个作品，一次切换/回滚。旧版 122 键一次选完；舞台与服装同开，退出舞台后 106 普通动作和服装不变。去重后也可[作为单包发行](P4.md)。 |
| 2 | **剧情节点补丁与可等待的游戏操作**。按模块、函数、语义锚和预期旧值合并；激活时复核底包，处理冲突、存档分支、取消和恢复。 | 两个 M19 不同节点补丁可合并；同节点矛盾和旧基线漂移明确拒绝。M07 经自然入口进出，胜败、读档、拔包均不污染主档。 |
| 3 | **作者预览能观察游戏状态**。提供 HUD 安全区/命中框、焦点和相机所有权；MCP 区分加载中、可绘制和脚本等待。 | 预览提前提示头像遮挡。御剑调试在加载段两次因无可抓取 Vulkan 帧失败，跨过该段才取得画面；应能等待下一次实际呈现，不依赖猜帧数。 |

XR、三维世界地图和公网传输分别需要平台宿主、场景生命周期与网络服务。不要把这些缺口等同于缺少某个 C++ 函数 ID，也不要为单个作品加私有引擎开关。

## 复查和复跑

以下为本机私有实验路径；从独立工作树根运行。`check.py` 只复核已有证据，不会启动游戏或重建证据。存档、原游戏数据、签名私钥、转换素材和二进制均不入库。私有试验包不作公发。

```powershell
$o='I:/PAL4/objs/mod-s4'; $port="$o/ports"; $z="$o/p3"
$p='tools/mods/ports'; $cli="$o/vm/pal4_mod.exe"; $exe="$o/vk/pal4-windows-vulkan.exe"
python -B "$p/catalog.py" I:/PAL4/projects/pal4plus-mods
python -B "$p/check.py" --root $port --mix "$port/mix3" --device "$port/device1" --actor "$port/outfit-live2" --camera "$port/cam2" --flight "$port/flight4" --parallel "$port/parallel2" --events "$port/events/v1" --layout "$port/layout3"
```

新一轮用独立、未使用的输出位置。按各子目录说明分别准备 `view`、`classic`、`events/v1`、`outfit/installed3`；在 classic 下保留 export.json 和原生探针的 interpreter.log。`$data` 是本地游戏数据，`$m01` 是私有 106 试玩目录，`$m13` 是 90500 的 M13 入口档，`$q05` 是 161100 战前档。`$archive` 为 M11 原始 0.4.0 ZIP，`$key` 为签 classic.voice 时使用的私钥。各项按顺序执行，任何一步失败应保留原始日志，不把旧结果混入新目录。

```powershell
python -B "$p/parallel.py" --host $cli --official "$z/official2" --out "$port/parallel2" --archive $archive
python -B "$p/combine.py" --host $cli --out "$port/mix3" --grant network.session "$port/view" "$port/classic" "$port/parallel2" "$port/events/v1" "$port/outfit/installed3" --disable-on-conflict local.feaststage
python -B "$p/device.py" --adb $adb --serial $em --avd p3 --native "$z/x86" --libcxx $androidLibCxx --mix "$port/mix3" --output "$port/device1"
python -B "$p/camera.py" --mix "$port/mix3" --exe $exe --data $data --slot "$m01/save/10.dat" --output "$port/cam2"
python -B "$p/flight.py" --mix "$port/mix3" --exe $exe --data $data --slot $m13 --output "$port/flight4"
python -B "$p/classic/layout.py" --exe $exe --data $data --slot "$m01/save/10.dat" --host $cli --classic "$port/classic" --key $key --out "$port/layout3"
python -B "$p/outfit/play.py" --host $cli --profile "$port/outfit/installed3" --packages $legacyTestPackages --proof "$z/android-proof" --output "$port/outfit-live2" --exe $exe --data $data --fixture $m01
python -B tools/mods/network/verify_vk.py --profile "$port/parallel2" --output "$port/loopback" --exe $exe --data $data --slot $stockSlot
$route=@('--exe',$exe,'--data',$data,'--mix',"$port/mix3",'--slot',$q05,'--output',"$port/m19c")
python -B "$p/classic/battle.py" @route --intro-only
python -B "$p/classic/battle.py" @route --read-intro > "$port/intro.json"
```

`device.py` 使用专用测试 AVD、对应 ABI 的原生程序和 NDK 运行库。`network.session` 只授权给私有回环实验。M19 的 `--read-intro` 只读验收已有入口日志，`observedBattle` 表示是否产生战斗停点文件。另开输出目录运行默认模式可对照进战时的对手，不会打完整场。复跑后再执行上面的 `check.py`，同时人工看 HUD 对照图。
