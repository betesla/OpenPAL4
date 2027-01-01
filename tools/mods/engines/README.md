# S7.3 · Windows 本机定制引擎槽

这是独立于游戏进程的 Python 3.10+ 后端（依赖 cryptography），只接收本地文件。没有联网、
远程签发、发布或替换现有安装的命令。不要把管理目录设为游戏、正式档、普通包或作者源码目录。
本模块不使用普通 MOD 作者信任库。**原生进程拥有当前用户权限，私有分支不是系统沙箱。**
只能信任已独立核对的原生作者公钥，不能从安装包本身导入信任。

下列独立命令仅用于未绑定管理器的槽库。已绑定的配置必须改用 [统一交接](../manager/INTEROP.md) 的 bind_engine、rollback_engine、recover_engine 和 verified_game，以免槽、配置与私有存档分支脱节。

在仓库根目录运行；示例中的变量由调用者提供。CLI 返回 JSON，GUI 可直接使用
Tools 下的 Python API：从 tools.mods.engines 导入 EngineStore，传独立根目录，
调用同名方法。安装、激活、回滚和运行均为同步接口，GUI 应在工作线程调用；
status 不启动任何程序，可在试启时读取 pending，installed 表示签名元数据可读而非游戏已启动。

    python -B -m tools.mods.engines --root $root trust test/OpenPAL4 $publicHex --accept-native
    python -B -m tools.mods.engines --root $root install $manifest $signature
    python -B -m tools.mods.engines --root $root status
    python -B -m tools.mods.engines --root $root activate $slot $profileLock --saves $numberedDatFolder
    python -B -m tools.mods.engines --root $root play
    python -B -m tools.mods.engines --root $root recover
    python -B -m tools.mods.engines --root $root rollback

VK MOD 健康试启可显式追加 `--mod-root <签名配置根>`；只复制其 `library/`、`profile.json`、`trust.json` 到新私有分支，记录并在恢复/重启时核对内容摘要。健康播放器从同一分支定位这些文件，实际初始化 provider 并核对活动锁，不向 MOD 传正式存档位置；不指定该选项保留原有测试程序协议。配置必须由玩家或本地管理器明确提供，不能只凭计划锁声称签名包已加载。

`verify_vk.py --exe <私有VK exe> --mod-root <签名根> --lock <锁文件> --output <不存在目录> [--saves <私有编号档目录>]` 生成临时本地签名的三个引擎版本，尝试健康、损坏配置拒绝与回滚；需要支持健康协议的真实私有播放器及其同目录 DLL/SPV。该测试不发布，也不验证完整游戏、GPU、移动端或网络。当前功能仍须实际构建和运行后才能声称通过。

## 本地制作与验收

沿用 [Windows 更新清单](../../../launcher/core/update/update_manifest.cpp) 的 4096 字节
UTF-8 标量 JSON；[清单测试](../../../launcher/tests/update_manifest_tests.cpp) 中的 platform、
versionName、portVersion、coreVersion、tag、file、size、sha256、releaseNotes 规则照旧。
ZIP 和清单同目录。例：windows、0.1.2、windows-v0.1.2、OpenPAL4-Windows.zip；
coreVersion 仅为元信息，不替代端版本或包 ABI。在签名前另加：

| 字段 | 例子与语义 |
| --- | --- |
| nativeSource | test/OpenPAL4；与 Windows 更新仓库 owner/repository 及独立原生公钥绑定 |
| nativeArch | amd64 或 arm64；与本机和 PE Machine 同时核对 |
| nativeEntry | bin/engine.exe；ZIP 相对路径 |
| nativeBootstrap | 可选，ZIP 内启动脚本相对路径，以绝对路径作为唯一额外首参数，不通过 shell |
| nativeAbi | 1.0.0；与 S1 profile.lock 的 hostApi 精确匹配，不能仅看 coreVersion |
| nativeCapabilities | 例如 combat,scene；引擎提供的能力须覆盖锁声明的全部能力 |

使用独立 Ed25519 私钥签发**清单文件原始字节**，签名文件是 64 个原始字节。可使用
cryptography 的 Ed25519PrivateKey.sign(manifest.read_bytes())。任何字段修改都需重签；
同源换钥会被拒绝。普通更新清单未经原生签名不可安装。这里只接受本地交接，不解析网络重定向。

安装校验后保留完整 ZIP、清单、签名，槽 ID 为清单的 SHA-256。运行前重新验签、校验 ZIP、
解包到独立临时目录，避免叠加旧 DLL。试启在 branches 下新建独立目录，复制锁及所选目录
的一层数字 DAT/PNG 至 user/save；不传源路径给子进程，不回写，不沿用上个版本写过的存档。
不传 --saves 即空分支。新进程接收 --save-root、--logs，以及以下协议：

1. 环境 PAL4_ENGINE_LOCK 是锁副本绝对路径，PAL4_ENGINE_SLOT 与 PAL4_ENGINE_LOCK_SHA256
   是本次槽及锁摘要。原生作者应加载本次配置并核对基础包、所需数据及初始化结果。
2. 收到 --pal4-engine-health 时必须无界面试启，完成自检后原样写出 PAL4_ENGINE_CHALLENGE
   的 ASCII 字节至 PAL4_ENGINE_RECEIPT，不加换行，退出 0。超时、非零、缺回执、改锁均不会切默认。
   这是原生程序的自报告，不是可信执行证明。未接入协议的旧版游戏不支持此入口。
3. play 从当前健康记录重新校验并传入 --play；正式入口不携带挑战。运行所需资源和
   普通包加载由定制引擎负责，本工具不把宿主的开发会话、正式档或私密配置注入子进程。
4. recover 清理未完成候选记录，从最近健康记录开始核验槽、锁及分支，不执行引擎、不迁移存档；
   rollback 跳过当前版本，恢复此前通过确认的组合。失败候选的私有分支保留。管理器写操作
   用 Windows 文件锁串行化，进程意外中止后可重新进入。

    python -B -m unittest discover -s tools/mods/engines -p test_engines.py -v

测试只在临时目录生成新密钥、ZIP、锁和测试档，使用本机 CPython PE 作为真实 Windows 子进程，
不运行游戏，不触碰任何发行包。覆盖 A 健康、B 退出失败/无回执/超时、重启中断恢复、
后续版本成功和主动回滚、槽损坏回退、来源/签名/路径/ABI/能力拒绝。
不是正式 VK 播放器或 GPU 验收。手册引用的 Windows update_install_tests.py 不在此树；
现有端测试是 [windows_launcher_tests.cpp](../../../launcher/ports/windows/tests/windows_launcher_tests.cpp)。
其他平台明确拒绝，未启动安装器，不代表移动端、Apple 或 Switch 设备安装成功。

## Android 双应用交接的判据

引擎槽面板和资料导出由同一启动器接收 Activity 结果。启动器统一在一个 `switch` 中分派请求，给每个动作分配独立常量；禁止在新增分支前用连续数值范围吞掉其他结果。导出完成不能确认试启，外部 Activity 能打开也不代表已选择。只在接收端证书、版本、ABI、模式、分支、单次 nonce 及配置锁核对成功后处理回执：

- 试启：`engine.probe.ready` 表示已写入绑定。取消或收到错误回执必须保留原选择。互换两个应用的方向，生成的私有分支必须不同。
- 启动和继续：`engine.play.ready` 记录 mode、接收方、锁和分支。还须核对接收端实际进入的场景与原生保存，前后两代 HEAD、旧代摘要、调用方主档和反向试验分支。不能仅凭启动器不再忙或回到标题判断存档已提交。
- `engine.handoff.failed` 表示已返回但未能确认。不要伪造收据或直接覆盖旧分支。测试时应同时记录来源包、目标包、双方签名、APK 摘要以及此次调用的时间边界，避免复用上轮的成功日志。

### 交接返回与会话所有权

Android 的接收页面和游戏窗口同进程，但不一定在同一个任务里。一次交接用一张进程内票据绑定接收页面和原任务，外部 Intent 不能提供返回目标。`EngineTrialExit` 在主线程串行处理两种顺序：接收页面先恢复，或游戏先退出。只有 SDL 销毁和内容租约关闭完成、接收页面已经恢复，才在工作线程中核验当前回执与调用方签名。探测成功不等于已经允许再次启动。手动从最近任务切回不应提前清理运行中的快照；调用端已放弃时只清理本次导入副本，不发布存档。

前台正常退出时尝试恢复原交接任务，按 HOME 暂停不主动切换。`REORDER_TASKS` 仅由独立 MOD 管理器构建的清单声明，普通玩家包不需要此权限。系统拒绝时记录问题，不据此推定交接成功。

最小回归：在独立输出目录编译并运行 `launcher/ports/android/tests/EngineTrialExitContract.java` 与同包的 `EngineTrialExit.java`，覆盖两种销毁顺序、重复回调、后台和放弃。设备上还要双向连续试启两次，不插入人工等待；开局存档、正常退出、继续后核对上一代摘要和位置，确认未手动切换任务且每次回执的 nonce、锁、分支都正确。普通、管理器、离线安装调试三组清单分别核查导出属性。
