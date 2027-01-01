# Windows 启动器、游戏设置页与管理器交接

本目录提供后端和 Tk 源码，不含已构建或发布的独立 exe。仅当用户本机自行配置、
并由宿主在进程创建前设置 `PAL4_MANAGER_EXE` 为可信管理器的绝对 exe 路径后，Windows VK
开发构建（`PAL4_MOD_COMBAT=ON`）的启动器首页与游戏设置页才有管理入口。无参数启动
VK 程序即可在首页使用；传入命令行参数仍按原约定绕过启动器。两个入口共用
[Windows 进程边界](../../../launcher/ports/windows/mod_manager.h)，只启动该固定 exe，
不带 MOD 提供的参数、也不经 shell。打包后的
`gui.py` frozen exe 无参数运行时，仅从同目录 `manager-launch.json` 加载：

```json
{"host":"I:/private/bin/pal4_mod.exe","managerRoot":"I:/private/manager","engineRoot":"I:/private/engines"}
```

允许可选绝对 `devSession`、`data`（本机原版 gamedata 目录，须含 script.cpk）和 `ui`（仅本机显式指定的 RmlUI 根，须含 layouts/MainWindow.rml；缺省不传 --rmlui-data，沿用玩家原搜索规则）；拒绝未知字段、相对路径和链接配置文件。必须由玩家或
可信安装器创建和保护该配置；MOD 包不能创建、修改入口或指定运行参数。Python 源码
直接运行仍使用 README 中显式 CLI 参数；源码模式不会假装游戏有可启动的 exe。

通过 Launcher 首页的受管启动入口，重新调用 native `plan` 并比较当前配置锁、健康引擎
分支锁及整个签名 MOD 快照；待恢复、损坏或不匹配时拒绝启动。用户需先试启/验证
匹配的引擎版本与配置。启动采用 EngineStore 固定参数和私有存档/日志，等待退出，
不经 shell；exe 模式仅把自身可信入口放入游戏的 `PAL4_MANAGER_EXE`。游戏中再打开
管理器是独立进程，当前已运行游戏不会自动切换新配置。绑定后禁止独立回退引擎或配置；按以下接口切换完整组合。

- `bind_engine(manager, store, slot, candidate=manager.preview(profile), saves=None)`：新配置预演后直接绑定，不提前调用 `manager.activate`。省略 candidate 表示为当前计划选择引擎。槽需先完成独立原生签名安装。首次可指定隔离存档目录；后续默认从最近同世界健康分支**复制**数字槽、预览和保留的兼容分支，不覆盖来源。不同世界不互抄。
- 先验证计划、签名、资源和存档路径，在新分支试启并确认回执，最后发布管理器绑定标记。写入错误恢复原指针。中断若留下不匹配的两份状态，启动拒绝运行；`recover_engine(manager, store)` 优先重验已提交的完整组合，必要时回到更早的可用组合。
- `rollback_engine(manager, store)` 跳过当前组合，逐一检查旧代完整锁、签名档案、原生 ABI、快照与历史分支。不会覆盖用户存档。回退后较新分支保留在磁盘，但不再作为当前分支。未绑定的独立仓库仍支持旧的单独回退。
- `Manager.status()["binding"]` 包含 planned、slot、branch、lock、modRootSha256、engineRoot；空值表示尚未绑定。

GUI 计划配置、会话活动锁和游戏内真实命中是不同状态。来源诊断可读取开发会话的
`session.inspect`，但其活动锁不证明执行，探针更不是实战命中。没有真实状态时明确
显示未知；游戏设置页显示的 `not_hit` 则来自游戏进程实际 observed 数据，两者不做
虚假合并。切换配置后必须重新预演；修改配置文本后不允许应用旧候选。

## 一次性私有组装

```powershell
# 仅 Windows，本机已有 Python、PyInstaller、Tk、cryptography 和编译好的 VK/host。
python -B tools/mods/manager/build_private.py --exe $vkExe --host $hostExe --catalog $mods --proof $privateReport `
  --save $isolatedDat --data $gamedata --output $freshOutput
```

`$mods` 为含 13 包的 APK 资产目录；`$privateReport` 是独立核对过公钥的配套验收报告。仅选私有测试档；输出须为全新树外目录。脚本顺序执行 PyInstaller、导入、冻结版隐藏 Tk 控件测试、临时 Ed25519 引擎签名、健康试启、篡改签名及配置锁拒绝、换槽和回退。两个原生槽是同一份 VK 二进制不同签名版本清单，不能推断不同引擎版本之间完全兼容。只把播放器、DLL 和 SPIR-V 放入原生包；绝不将原始游戏数据、存档或私钥放入该包。存档副本在输出的测试源和分支，目录不可发布。清单只绑定本机路径，移动目录后要重新组装。

检查 `result.json`；`dist/VKModManager/VKModManager.exe` 可供 `PAL4_MANAGER_EXE` 使用，`Play-Managed.cmd` 只在手工运行时设置该变量并打开无参数 Launcher。管理器中没有开始游戏按钮；首页开始时传 `--managed-play`，可附加 `--data <本机目录>`；章节模式缺少原始数据必须拒绝，独立世界不传数据目录给游戏。组装脚本不启动游戏画面；验证实际场景另用下方 `verify_vk.py`，所选槽号必须与输入 DAT 文件名一致。

## 切换世界与私有分支

安装后，当前基础包不能当普通扩展停用。选中另一份验签通过、角色为 base 的包，使用“切换世界”确认清空当前扩展及选择；之后可单独启用目标世界的扩展。签名锁满足 `providers["world.grid"] == [base]` 时，引擎健康探针实际打开该世界、检查地图和运行时锁，再关闭，不创建 SDL 窗口；普通启动复用 `--world` 输入和 VK 绘制，不要求提供战斗接口或原版数据。非受管 `--world ROOT` 的原始布局不变。

管理器只为同一签名、同一世界、同一入口种类复制历史分支。网格世界只复制 `user/save/world.dat`，不读取章节数字槽；世界宿主另行检查分层档中的世界 ID 与签名。保存时不修改 `mod-root`，也不覆盖未读取过的旧进度。

```powershell
# 仅在具备 3840×2160 测试屏的独立 Windows VK 测试机操作。
python -B tools/mods/manager/verify_world.py --manager $privateExe --proof $privateReport --output $newOutput
```

脚本按测试报告 world.profile.json 选取样例；复用已核验的私有引擎和签名包，但另建独立仓库，不使用玩家存档。每次运行前重查显示器，隐藏 VK 进程。验收战斗存档、停用日志层继续、重新挂载并获胜、三次完整分支回退，并导出 `world.json`、逐帧 BMP、日志与显示器列表。此玩法序列仅针对配套测试地图，运行时没有指定包名。

## 自测与本机入口

```powershell
python -B -m unittest discover -s tools/mods/manager -p 'test_handoff.py' -v
python -B -m unittest discover -s tools/mods/manager -p 'test_binding.py' -v
python -B -m unittest discover -s tools/mods/manager -p 'test_manager.py' -v
python -B tools/mods/manager/gui.py --self-test --host $hostExe --fixture $signedFixture --output $newOutput
```

`test_handoff.py` 使用替身验证拒绝路径；`test_binding.py` 使用本地临时签名的 Python PE 和测试计划验证真实健康进程、换槽、失败、中断恢复、回退和存档分离，不能证明图形游戏已进入。另有三道本机检查：

1. 在单独的树外目录运行 PyInstaller。显式提供 `--paths tools/mods/manager --paths tools/mods --paths tools/mods/dev`、`--onedir --windowed --name VKModManager`，将 `--distpath`、`--workpath`、`--specpath` 均指向私有目录。附带 `--add-data "tools/mods/manager/verify.cjs:."`，作者目录签名校验还需要本机 Node。以 `tools/mods/manager/gui.py` 为入口。先用上述 `--self-test` 参数运行生成的 exe，确认 `gui-self-test.json` 包含四包、预演、来源和回滚结果。它调用真实 host，窗口隐藏。
2. 取 `<自测目录>/manager/state.json` 里的 `active`，将 `generations/<active>` 和其中 `lock.json` 分别用作 [引擎试启](../engines/verify_vk.py) 的 `--mod-root`、`--lock`；只用私有 `--saves`。把已验证的本机 host、manager、引擎仓库和 gamedata 配置到上述 JSON。健康探针不加载显卡或存档。
3. 用**从未进入过游戏的测试分支**执行 `python -B tools/mods/manager/verify_vk.py --manager <绝对exe> --output <新目录> --slot 22`。复用 GUI 的实际交接函数，附加 `--hidden`、限时、测试屏和指定私有槽，检查重验签名锁、实际读档、脚本安装和源槽字节。它不代替玩家从设置页手点回到管理器的 UX 验收。

## Android：外部引擎和私有进度

Android 不运行 PC 可执行文件，也不向其他应用传送主档。Launcher 使用已安装的独立引擎 APK。V1 只用于发现；显式 V2 请求携带一次性的只读配置快照。不能把不认识的操作降级成“开始游戏”。普通内置引擎、独立试玩与此协议无关。

| 操作 | 接收端责任 | 可提交条件 |
| --- | --- | --- |
| `probe` 试启 | 验证调用应用、签名、包、内容块及原生锁；在隔离目录准备运行 | 匹配会话的就绪回执，**不创建进度** |
| `play` 开始 | 只复制本身份最后提交的私有存档树；首次为空 | 玩家正常返回，校验完整成功回执再提交 |
| `continue` 继续 | 从同一分支检查后台档，由游戏实际恢复 | 缺档、恢复失败或独立世界不支持时明确拒绝，不得以打开标题页冒充成功 |

- 路径由接收端决定，不接受外部路径、任意命令行或对方的 DAT。双方分别核对调用者、引擎与配置。异签需要接收方本次授权。回执须匹配 nonce、锁、分支、模式及试启标志。
- 分支键由双方包名与证书、接收端构建版本与 ABI、完整配置锁、按包 ID 排序的信任键计算；nonce 只去重。换锁或换引擎版本需重新试启。恢复原身份与原锁后可回到原分支。旧的粗粒度分支不隐式合并，新协议不承诺自动跨版本迁档。
- `EngineCampaign` 在私有目录保留最近两代，提交前复核旧 HEAD；并发过期、异常返回、损坏指针、特殊文件或超限时拒绝发布。每代最多 8,192 个条目、24 层、512 MiB。提交点是接收端原子更新 HEAD，不是跨应用事务。系统提前结束进程会丢弃未提交改动；提交之后调用方丢失回执不会撤销已提交进度。
- [本地分支契约测试](../../../launcher/ports/android/tests/EngineCampaignContract.java)只检查文件和代际行为。[应用间试启](../../../launcher/ports/android/tests/ModEngineContract.java)、真实游玩写入和继续读档需在隔离设备另验。


### 版本化能力和签名试玩

受管 Windows 原生清单 nativeCapabilities 沿用逗号分隔字符串。新版可同时声明旧名称和如 vk.presentation.focus@1 的完整版本名；仅接受非零、不带前导零的十进制主版本。名称按原锁逐项精确匹配，@2、无版本、公共前缀均不能满足 @1。原生清单的 4096 字节上限、独立签名及本机架构校验不变。构建受信本地槽时，从与播放器相同且已核对的封存能力表取可用集合，不可只取空基础配置所需的子集。

普通启动仍在健康分支内进行。独立 DAT 试玩不覆盖该分支：从当前已验证且仍绑定的签包代提取选择的试玩槽，在独立目录联动设置 profile.lock、mod-root、user/save/0.dat、logs 及 PAL4_ENGINE_LOCK；复验同一配置摘要，复用已验证块库，不复制个人进度或待合并设置。此路径不用于 grid 世界。健康回执不等于成功进入游戏。
