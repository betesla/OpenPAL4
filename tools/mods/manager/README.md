# S7 管理器后端（开发中）

### 玩家遇到多包冲突时

PC 和 Android 在启用 MOD 时用同一宿主预演。唯一候选、基础资源只有一个扩展覆盖时仍按宿主默认规则处理。需要决定时显示目标、作品名、包 ID、版本和替换处理器；同名包请核对 ID。勾选后点「验证并应用」。取消或后续校验失败不会切换配置。

* 资源、接口、替换函数可以只改该目标。未分组资源还可一次确定同目录且竞争方完全相同的若干项，范围见按钮数量。不会扩展到子目录、已有明确来源、其他候选组合或整套作品；单次批选最多 512 项、16 方。整套来源按单独的资源族候选处理，确认会替换对应目录里的旧选择。
* 作者声明不能共存时，选择保留的一方，另一方连同其作品分片停用，不卸载、不删除存档。当前配置移除停用包的设置及失效绑定，其他设置保留。若又缺依赖，必须继续处理或取消，不能强制通过。
* PC 未选中整套作品时点「冲突选择」，选中整套时该位置仍为「整套来源」。Android 在「来源诊断 → 冲突选择」可查看资源组和已指定的单项。重选时先移除本项请求再按目前的签名包预演；没有竞争时自动采用默认结果。应用后 PC 用「回退」，Android 用「来源诊断 → 回退配置」恢复上一次配置（需原包仍可用并通过校验）。这是配置切换，不是游戏存档回档、归档版本回退或正在运行的游戏已刷新。

`Manager(directory, host)` 是可由 GUI 或引擎管理器调用的单写入者 Python API；目录必须是私有管理目录，不能指向游戏资源或玩家存档。`trust_author` 显式确认作者及公钥；`cache_catalog`／`catalog` 保留来源、时间和离线作者目录。目录只是发现信息，包信任由 native host 验签。下架只更新缓存，不删已安装项。

`signed_feed` 用 Node 内建 Ed25519 验证原始更新清单字节；`install_signed_batch` 先验证各 feed，显示目录版本/大小差异，续传包，并要求跨作者显式批准。可选 `dependency_provider(id)` 为已验包声明的必需依赖提供签名源，也可提供已安装依赖的新版本；native `plan` 是版本及冲突的最终依据，profile 必须包含所需启用项，安装本身不启用。`download_task` 保存进度和部分文件，`recover` 在获得 OS 单写锁后标记中断任务，允许用同一身份续跑；`download` 检查 HTTPS、剩余空间、Range 和最终大小/SHA-256。`install_batch` 先对所有本地文件调用真实 `pal4_mod inspect`，并在提供 profile 或升级已启用包时先 native plan，再一次替换已安装索引；安装不启用。`uninstall` 拒绝活动项和被已安装项依赖的包，仅移除索引，保留内容与用户数据。

`preview(profile, previous=...)` 调 native `plan`，可传提供者与冲突选择；`activate(candidate)` 重新校验包、信任和锁后发布配置指针，`rollback()` 检查上一锁后切回。`status` 区分已安装、计划配置与未知运行状态，不假装游戏已加载。包和配置历史不会自动清理。

`test_manager.py` 的默认测试使用假 host，仅验证 Python 控制流，不证明签名或真实解析。设置 `PAL4_MANAGER_LOCAL_SIGNATURE=1` 可用本地临时 Ed25519 密钥测试 feed 签名与篡改；设置 `PAL4_MOD_HOST` 与 `PAL4_MANAGER_FIXTURE`（包含 `library/`、`trust.json` 和 `profile.json` 的真实 S2/S3 私有候选）可额外运行真实 host 集成。具体执行和结果由调用方记录。

## 已签包与外置块

[切块与描述符协议](../streams.md) 沿用普通小包签名。调用 `install_batch` 时，条目默认从 `.p4mod` 所在目录的 `store/` 导入块，也可显式指定 `{"author": "demo", "id": "demo.movie", "path": package, "store": block_directory}`。目录参数必须来自本地调用方，不能取自主包内的任意路径或下载链接。管理器先通过原生 `stream-plan` 确定每个包的真实块清单，按唯一摘要预估新增空间，逐块检查长度和 SHA-256 并原子放入 `<manager>/generations/store/<sha256>`。它与所有配置候选平级；原有 `<manager>/store/*.p4mod` 只存小包。已有块直接复用，不创建硬链接，不因停用或回退删除共享块。缺块、损坏、取消不切换已安装索引，已导入的完整块可供下次复用。

`preview/activate/rollback` 只核查原生 `plan.streams` 声明的生效块；停用包的缺块不阻塞其他配置。同一管理器进程可复用最近验证过的文件身份、时间与长度记录，降低多次预演成本。元数据缓存不是最终安全依据，原生读取仍独立校验 SHA-256。当前下载器只取签名小包，不自动联网补外置块。

## 双端离线目录与包级签名

`Manager.trust_package(author, package, public_key)` 只批准完整包 ID，不授予子前缀权限。相同前缀下可有多个独立签名，例如泳装与阵容包。旧式 `trust_author` 的点结尾前缀仍适用，但不能与异签名的包级授权叠加。不要用整个 `demo.` 给多位作者代签。已有签名不一致时拒绝导入；不得从目录复制公钥当作独立批准。

```powershell
# $mods 指向 APK 打包前的 assets/mods，$trust 位于目录之外，已独立核对各个公钥。
python -B tools/mods/manager/offline.py --host $hostExe --manager-root $privateManager --catalog $mods --trust $trust

# 仅对私有 13 包测试集进行全计划比较；$newOutput 必须不存在。
python -B tools/mods/manager/verify_catalog.py --host $hostExe --catalog $mods --proof $report --output $newOutput
```

`install_catalog(directory, trusted_keys)` 先检查摘要、版本、来源、签名与原生计划，全部成功后一次发布作者信任和安装索引。首次建立只选 `pal4.base` 的配置。已有配置仍使用原来选定的版本直至显式换代；禁用包只在安装库中，不复制入新配置和引擎分支。测试工具读取 [Android 离线目录](../android/README.md) 配套 PC 对照，验证展示组合、增强组合、冲突与各个手选结果、独立世界、重复导入、签名变更拒绝和回退。该验收不运行游戏。

## 独立 GUI 与隐藏自测

`gui.py` 是 Tkinter 窗口，直接调用本目录 Manager、独立 EngineStore，以及可选的 S3 `Channel`。普通运行由使用者显式指定私有目录：

```powershell
python -B tools/mods/manager/gui.py --host $hostExe --manager-root $privateManager --engine-root $privateEngines --dev-session $session
```

省略 `--dev-session` 时不连接游戏。引擎是原生信任边界；信任和试启均需明确确认。未绑定引擎时应用配置发布计划锁；已绑定时先试启配套引擎，再一并切换锁与私有存档分支。健康探针成功不表示当前游戏进程已加载。开发会话“调用轨迹”无 runId 时是现有 S3 的探针，不冒充实战。

隐藏自测不启动游戏，需真实 native host、Python Tkinter 和可导入的引擎后端依赖；`$newOutput` 必须不存在：

```powershell
python -B tools/mods/manager/gui.py --self-test --host $hostExe --fixture $signedFixture --output $newOutput
```

fixture 是含 `library/`、`trust.json` 和 `profile.json` 的私有签名包目录。自测建立隔离管理目录，创建隐藏 Tk 窗口、调用刷新与来源诊断按钮，实际安装/预演/应用/停用/回退并读取引擎状态，写 `gui-self-test.json`。可追加 `--dev-session $existingSession` 查询正在运行的会话和轨迹；自测不会创建或启动该会话。引擎状态检查不等于引擎安装、健康确认或设备验收。

**尚未完成：**此实现不是 S7 完成声明。依赖源选择由回调提供，自动从作者目录查找、版本范围选择、可验证的密钥轮换证明、合包迁移和共享资源归档、完整运行会话状态及多平台引擎槽验收均未完成。当前 native host 限制单包 64 MiB，管理器同步拒绝超限包；外置分块只提供大文件访问，不等于影片已接入或解码通过。虽然文件内容先 fsync 且指针原子替换，目录 fsync 和真实断电保证尚未验证；安装空间预估不包含所有系统开销。缓存/任务为本地不可信数据，不能代替签名验证；下载链接不应带持久凭据。取消批量安装时已写入的无引用内容可能保留，但已安装索引不切换。无功能将包自动部署到游戏或写玩家档。

游戏设置页、固定本地入口、健康引擎匹配启动和验收边界见 [INTEROP.md](INTEROP.md)。

## 签名作品与资源族

作者可在每个分片的签名 manifest 放相同的 `work: {id,name,members,families}`；成员同版本、同可信签名。解析器拒绝残缺组、声明/签名/版本不一致；旧包不带 work 时行为不变。`families` 是包含结尾斜杠的逻辑前缀，供工具生成选择，不授予额外资源权限。宿主 profile 可添加 `resourceFamilies: {"actors/palactor/106/":"作者.分片"}`；选择须覆盖此族每个资源，与逐键选择矛盾、前缀重叠或资源缺失时拒绝。锁仍保存逐键实际提供者，避免改变既有锁格式。

PC GUI 的「导入作品」选择所有以包 ID 命名的 `.p4mod`，并提供已信任作者；工作线程核对签名、完整声明、版本和摘要后一次提交安装索引。列表折叠成作品，子项也按整组启停和卸载；「作品回退」恢复整组上一版本，活动配置仍经过 native 规划检查；「整套来源」将资源族映射到该作品或用户指定的竞争包，移除这些族的逐键覆盖，再经普通预演与应用，失败不改当前配置。卸载保留存档及内容快照。请先停用作品才能卸载。普通未分组包仍沿用原来操作。

API：`Works(manager).import_entries(author, [{id,path}, ...])`、`list()`、`describe(id)`、`profile(profile,id,enabled)`、`families(id)`、`rollback(id)`、`uninstall(id)`；`install(work,entries)` 接受显式完整成员、版本和 SHA-256。`families` 只生成所选作品的候选；是否能与其他实际启用包完整组合由 native resolver 最终校验。作品声明是经用户信任密钥签名的元数据，不改变作者信任机制。GUI 索引仅显示已登记的作品，不把未登记旧包按名字猜成作品。

无论普通本地批量、目录下载还是签名更新，安装均经过同一个作品完整性门禁；完整作品可通过普通批量导入并自动登记。任何成员单独替换、单独卸载均拒绝；对旧管理器遗留的未登记作品，修改或卸载前会检查其已签声明。相同版本及摘要重复导入不会覆盖作品的上一版回退记录。停用作品时一并清理该作品的 Hook 顺序、目标和带 `包/handler` 的选择。

启用作品遇到资源冲突时，PC 管理器在后台验签检查当前启用包的资源索引：只有作品各分片和一个单包对手均覆盖全部声明资源族时，才弹出一次「作品 / 完整单包」整套选择。选择会清除族内旧的逐键指定，提交后仍经 native resolver 验证；取消不改变配置。如果对手缺少任一族的任一资源，或声明、签名不一致，则退回原来的逐项冲突处理，绝不猜测缺失资源的来源。停用普通单包也会移除以其为来源的 `resourceFamilies` 选择。

## 包声明的试玩入口（开发中）

签名包可声明 `trials`，清单中的 DAT 和预览只可指向同包签名成员；用户界面不接受包指定的本机路径或槽号。原生 `trial-list` 和 `trial-extract` 会重新解析当前锁及签名，试运行将 DAT 放入独立新分支，禁止覆盖已有槽。当前 DAT 只做大小与头部检查，游戏加载时仍做完整读档校验；无效数据应保留原有玩家数据。预览图与 PC GUI 启动已经接入；远端块下载／修复已具备签名索引接口，但完整生产链路与设备尚未验收，不能将本节作为 P7.7 验收结论。

PC 管理器「试玩入口」在后台读取当前活动锁的签名入口；玩家确认后创建一次性独立分支，通过健康引擎的原有验证入口启动 0 号私有档。Android 的动态入口在启用和验签成功后出现，启动前重核当前 live 锁并提取到新 nonce 分支；旧内置 106/107 入口暂保留。试玩档只做长度及原版头部初筛，游戏负责完整读档校验；没有实际设备验收或故障注入结果，不应把分支生成视为游戏加载成功。

作者构建器收集 `trials[].save` 与可选 `preview` 签名成员；真实原生宿主的签名、列表、提取与字节比对样例见 `test_trial_native.py`。远端签名目录外置块的网络端到端验证、共享引用计数及崩溃恢复仍需完整验收，不能据此声称 P7.7 分发验收通过。

### 签名分块索引及修复

作者可针对已签包生成索引及分离签名（先提供独立信任的包公钥）：

```powershell
python -B tools/mods/manager/block_index.py --host <pal4_mod.exe> --archive <作品.p4mod> --trust <trust.json> --key <作者私钥.pem> --base-url https://example.org/store --out <全新blocks.json>
```

索引格式为 `{format:1,package,digest,blocks:{sha256:{size,url}}}`；`.sig` 是同名附加后缀的 Ed25519 原始 64 字节签名。PC 的 `block_distribution.repair(manager,author,package,raw,signature)` 先校验可信作者、公钥与包签名、包摘要和原生 `stream-plan` 的完整块集合，再按 HTTPS 下载并验证长度／摘要，已有正确块复用，损坏块先完整下载验证再原子替换。`install_signed_batch` 请求可携带 `blockIndex:{raw,signature}`；索引必须由调用方先取得，不能把未签 URL 清单当授权。下载复用原有任务与分块内续传。Android 已安装包详情可手动输入 HTTPS 索引地址，另取地址加 `.sig` 的签名；同样核对原生已签描述符并修复，已完整的块复用，断线重试目前按整块重下。Android 不自动获取或安装未批准的包，不接受 HTTP、凭据或重定向。两端均不会因修复而清除私有存档。

`test_block_distribution.py` 使用真实本地 Ed25519 签名和模拟宿主／传输；`test_block_native.py` 另用真实原生 host 及签名包核对描述符，网络传输仍为本地模拟。另见 [P7 验收手册](../ports/P7.md) 的 Android 私有模拟器 HTTPS 实测：从只含基础包的安装导入，第三块后故障重试。该测试走管理器与 JNI，不冒充实体设备的 UI 点击。签名试玩 PNG 可通过 host 的新 `trial-preview` 接口提取，PC 选择后显示预览，Android 在已有匹配 live 锁时后台加载预览；图片限尺寸，预览失败不等同包已加载。

## P8.6 内容引用、空间预算与显式回收

PC `storage.report(manager, engine)` 在管理器及引擎锁保护下核验安装、回滚、候选代和所有引擎分支的归档及签名块引用。`storage.estimate` 是保守估算而非空间预留。`storage.collect(manager, engine, dry_run=True)` 默认只预览；明确传 `dry_run=False` 才删除经重新核对的未引用内容。引用不完整、待处理事务、私有试玩或引擎正在使用时拒绝回收。不可省略引擎对象而声称检查过引擎分支。

Android 发起试玩时优先硬链接不可变归档，不支持时复制；快照仍按签名重新验证。存储页报告当前、回退和 live/safe 引用，`present-unverified` 仅表示尺寸匹配，不代表 SHA-256 已验证。空间预算在提交前重查，但不是空间预留。回收仅由用户在预览后明确确认；只清理未引用块，不清理包、私有试玩或存档。运行时共享跨进程租约，回收独占租约；发现私有试玩、待安装阶段或未知引用时失败关闭。旧 APK 不具备租约，切换到独立 P8 验证前必须确保旧进程退出。待处理文件不再自动清除，故障后的残留需要后续明确恢复机制。

本机 Python 自测（模拟宿主）：`python -B -m unittest test_storage test_block_distribution test_manager test_works test_trials test_gui_works test_selection`（在本目录运行）。Android 独立包的跨进程验收入口见 [P8 测试说明](../ports/p8/README.md)；模拟器回执和实体设备的验证边界见 [P8](../ports/P8.md)。
