# Android VK 多包本地验收

沿用 PC VK 的签名 `.p4mod`，不编译、不重打包已有程序。`catalog.py` 仅为本机双人阵容示例签名，然后调用已有 PC 原生阅读器的 `inspect` 和 `plan`。APK 资产、原始签名包、密钥、试穿存档和验收结果均放在仓库外。本目录不授予这些内容的再分发权限。

## P3 私有 ARM64：PC 同源基础包

新安装只启用 `pal4.base`。正常「开始游戏」使用普通存档；「跳过 MOD 启动」仅本次选择 APK 内置基础包，而非用户后来选定的版本。进入 MOD 管理器 → 内置目录 → 包详情 → 安装 → 已安装页手动启用扩展。试穿入口仅在试穿包装好、验签且启用后可用；原来的试穿槽不变。

同签名更新 APK 不覆盖已选包或配置。打开基础包详情可比较已安装和内置版本、摘要，预览验签并确认切换；可回退至之前的已验证版本。历史 `suite1` 报告继续使用原来的四包 `default`；新报告改用 `showcase` 保留该组验收。

```powershell
# $previous 是只读旧 assets/mods；$official 是 PC 输出（含 library、trust.json）。
python -B tools/mods/android/stage_official.py --source $previous --official $official --host $hostExe --stage $mods --proof $report
python -B tools/mods/android/stage_probes.py --fixture $p2Fixture --stage $mods --host $hostExe --output $newFixture
```

默认要求同一基础包签名公钥；不重新签名任何包。仅当明确创建全新隔离测试安装时才可添加 `--fresh-test-signer <完整64位十六进制Ed25519公钥>`，值须与独立核对过的 PC 新测试公钥相同。此时要求整个 assets 根不存在，APK 含隔离标记，不能用于覆盖历史安装或迁移旧基础包信任。设置 `-Ppal4Abis=arm64-v8a`，按下文使用 `compare.py --apk` 对比 APK 内文件、ABI 与基础包锁。设备回归在原命令后添加 `-P0Fixture $newFixture -RequireP2 -RequireP3Base`。同签名测试直接验证基础包升级、回退；隔离换签则要求旧包拒绝、取消不写库、签名冲突拒绝普通和安全启动。两种测试都保留原泳装包升降级用例。

### 独立引擎槽与实际交接

用下文的 Gradle 命令构建 `0.1.39-p3`，附加 `-Ppal4ModRender=ON` 可要求目标 ABI 必须有
shaderc；检查目标编译命令中有 `PAL4_ANDROID_MOD_RENDER=1`，不仅看 CMake 缓存。
保留主测试 APK，另用独立输出目录和 `-Ppal4ApplicationId=org.pal4.port.vkmods.slot`
构建伴生 APK。两者使用同一开发证书，分别装在同一个干净的测试用户中。只有独立引擎
验收需要第二个 APK；不要用它替换启动器，也不要将测试签名换入玩家仓库。

1. Launcher 的「引擎」菜单列出已安装且声明交接入口的应用。选择「验证并选择」，核对
   包名、版本、ABI 和证书 SHA-256 后才试启。「从本地 APK 更新当前应用」是另一个操作。
2. 仅向目标 UID 授予 2 分钟只读快照，包含选中的签名包、配置、锁和引用块，不含原作
   CPK、玩家档或密钥。解包总量上限 512 MiB，单包 64 MiB。目标应用独立导入游戏素材，
   验证快照、包签名和完整计划，使用自己的私有存档。不能把原生应用视为 VM 沙箱。
3. 真实 SDL 主机就绪后回传本次 nonce、试启标志及锁。失败不提交，回退也要重新验证。
   `host status=disabled … packages=1` 表示只加载基础包，不是没加载。设备私有目录内的
   回执使用临时文件和原子重命名，不依赖 Android 可能拒绝的硬链接。
4. 在下文设备回归命令后加 `-P0Fixture $newFixture -RequireP2 -RequireP3Base -RequireEngineSlot`。
   `$p2Fixture` 应同时包含 active、clean、ts-only 和 store，不能只给 active。保留
   `ModEngineContract.log` 和 `session-host.log`：两次成功的真实探测必须与 PC 锁相同；
   错误版本的试启和启动检查均应失败，恢复内置引擎。

P3 本轮为 API 35 x86_64 模拟器转译 ARM64 APK，另跑 x86_64 原生探针。下文更早的
真机记录不是这个版本的真机验收。完整步骤见 [P3 联调](../p3/README.md)。

## 原始输入和对照

- `--pc` 指向 PC 实测根，读取 `sets8q/artifacts`、`sets8q/{classic,four,replace,dusk}`、`story8q/{artifacts,pc}` 和 `isle1`。官方基础包内含物理伤害 TypeScript、Wasm、剧情、经济、演出、阵容和前向片元程序。
- `--hooks` 指向已验证的双 Hook 项目（含 `library` 和 `trust.json`）。`--swim` 下 `signed/1.1.0.p4mod` 必须与 `--trial` 的旧 Android 泳装包完全相同；后者还提供该包公钥、`10.dat`、`11.dat`、`106.png` 和 `107.png`。
- `--host` 为本地已有的 `pal4_mod.exe`。仅对资源包 `demo.duel` 使用外部私钥；可用 `node tools/mods/sign.cjs keygen <新密钥文件>` 首次创建，勿放到 APK 资产根或仓库。
- `--stage` 指向**新的**私有 `assets/mods` 目录，`--proof` 指向**新的**外部报告目录。二者不得混装。报告含原生清单、公开信任表、预演配置、锁与命名冲突，不作为 Android 运行输入。

```powershell
python -B tools/mods/android/catalog.py --pc $pc --hooks $hooks --swim $swim --trial $oldTrial --host $hostExe --key $privateKey --stage $mods --proof $report
python -B tools/mods/android/compare.py --stage $mods --proof $report --host $hostExe --apk $apk
```

`compare.py` 可追加 `--profile <手机导出的 profile.json> --lock <手机导出的 profile.lock> --session <同次启动的 last-session.json>`，
按相同参数在 PC 重新预演并比较完整锁、进程回执的锁摘要、全部包身份和已读取的模型来源。APK 校验按条目长度及 SHA-256 比较，不解压到原始资产目录。

## 构建独立 APK

沿用 [Android VK 依赖](../../../game/ports/android/README.md) 和 [PC 宿主依赖](../README.md)。
`$mods` 是 `$assets/mods`，选短的树外输出路径；`$deps` 为 `prepare.py` 产生的源码依赖目录。
先按目标 ABI 生成一次 NDK 运行时编译器，供所有材质包复用；不是为每个 MOD 编译原生代码。

```powershell
& ./tools/mods/android/shaderc.ps1 -Ndk $ndk -OutputRoot "$build/shader" -ModDeps $deps -Jobs 6
& $gradle -p game/ports/android --max-workers=9 --no-parallel :app:assembleRelease `
  "-Ppal4OutputRoot=$build/b" "-Ppal4Assets=$assets" "-Ppal4ModDeps=$deps" `
  "-Ppal4FfmpegRoot=$ffmpeg" "-Ppal4Sdl2Root=$sdl" "-Ppal4SdlMixerRoot=$mixer" `
  '-Ppal4VersionName=0.1.39-p3' '-Ppal4NativeWorkers=9' '-Ppal4ModManager=true' '-Ppal4ModRender=ON' `
  '-Ppal4Abis=arm64-v8a' '-Ppal4ApplicationId=org.pal4.port.vkmods'
if ($LASTEXITCODE) { throw "build failed" }
$apk = "$build/b/app/outputs/apk/release/app-release.apk"
python -B tools/mods/android/compare.py --stage $mods --proof $report --host $hostExe --apk $apk
if ($LASTEXITCODE) { throw "asset audit failed" }
# 仅用于全新测试用户；已安装时停止，不卸载或覆盖旧环境。
$installed = adb -s $serial shell pm list packages --user 0
if ($LASTEXITCODE -or $installed -contains 'package:org.pal4.port.vkmods') { throw "Use a fresh test user" }
adb -s $serial install --user 0 -R $apk
```

`release` 是本地优化测试变体，不是生产签名。Android 宿主、ABI 库和存储目录由 APK 提供。
PC 的 Windows 引擎槽/DLL、桌面编辑调试通道与联机中继不是导入 PC 配置时可安装的内容。
设备端核对 `files/mods/live/{profile.json,profile.lock}`，并与 `files/mods/last-session.json` 的
`lockSha256` 及各包 digest 对照。`safe` 只用于本次基础配置启动。

## 隔离真机回归

退出开发版游戏后，从 PowerShell 7（JDK 17、ANDROID_HOME、SDK 35、build-tools 35.0.0）运行：

```powershell
& ./tools/mods/android/test-device.ps1 -Serial $serial -BuildRoot "$build/b" -Proof $report `
  -PriorPackage "$swim/signed/1.0.0.p4mod" -Scratch "$build/new-device-run"
```

使用独立的、相同开发签名的测试 APK，仅安装在指定设备的用户 0。合约启动测试进程，
将仓库和存档重定向至临时目录；不改真实配置。对 96 行滚动复用、签名清单、批量确认、
损坏与回退、Hook 排序等做回归。`parity=PASS` 需要安装整个语料库，分别激活默认、显式展示（新报告）、
双人胜出、10 包增强和独立世界，逐字段比较 Windows VK 输出的锁。测试后卸载临时测试 APK，
不卸载游戏。`Scratch` 必须是新目录，包含私有输入副本，不能对外发布。

## 手机上要实际操作的用例

| 配置 | 预演证据 | 设备端应检查 |
|---|---|---|
| 官方基础包 | `classic.lock` 与 PC 原始锁一致 | 无扩展时主线仍能进入和战斗 |
| 手动启用泳装、四人出战、快速演出 | `showcase.lock`，物理提供者仍为 `pal4.base` | 分别读两份试穿档；检查阵容、敌人信息与演出；不把包已安装当成实际命中 |
| 同时开启双人出战 | `collision.error.json` 返回 `resource.choice` | `combat/formation` 可选双人、四人或官方三人，三份 `choice-*.lock` 逐一可比。首次求解不传旧锁；若自动复用旧锁，则需要显式改选入口 |
| 物理增强与限幅 | `last-demo.cap.lock`、`last-demo.power.lock` | 同一目标的两个 after Hook 可以交换顺序，不是全局包加载先后。用触及上限的战斗对照 |
| 神剑、商铺、剧情、暮色 | `extras.lock` | 对应菜单、商店、剧情节点或画面实测；特别是暮色需要设备端着色器支持，不能用 PC 锁代替 |
| 独立世界 | `world.lock` | 在基础包详情切换 `base=lantern.isle`，再启用 `lantern.log`。返回首页启动，不与 `pal4.base` 合并 |

`index.json` 的 `system/default/trial` 分别是系统必需、初始选择提示、附带试穿资源；即使旧目录标记了扩展默认启用，新安装也只选基础包。`role/profileBase/type` 区分基础包、扩展、所属世界和显示分类；`capabilities` 来自签名清单中的硬能力，不等于设备支持承诺。目录用于显示和选择，最终启用以本机签名、依赖、接口和资源解算为准。

## 0.1.38-mod4 本地实测（SM-G9810 / Android 13 / Adreno 650）

使用独立包名，未发布。PC VK 重构建播放器和 CLI；`pal4_mod_contract`、`pal4_mod_session`、
`pal4_windows_launcher_contract`、`pal4_mod_render_contract` 均通过。APK 的 18 个 MOD 条目和输入逐字节一致。
真机测试 APK 报告 `index=PASS`、`contract=PASS`、`parity=PASS`；校验 13 个签名包及四种配置。

| 设备实测 | 游戏进程锁 SHA-256 前 12 位（与 PC 相同） | 观察 |
|---|---|---|
| 5 包，选择双人 | `9255818b768c` | 手机安装双人包后默认停用；启用时弹出双人/四人/官方三选一；取消前后仓库逐字节相同。选择双人后游戏记录 `limit=2 hud=0 roles=[1001,1002]` |
| 10 包，四人 + 暮色 | `99e6bfb9f31e` | 107 场景读取换装本体和阴影、`render.forward owner=demo.dusk`、`limit=4 hud=1`；触摸扩展背包显示神剑 200 文，余额 60 文，未扣款 |
| 灯笼岛及日志 | `7253b6979344` | 两包独立启动、右移、保存、左移、读取后位置恢复；独立 `world.dat`，106/107 两档哈希未变化 |

测试发现设备拒绝私有目录间硬链接；启动代和事务备份改用独立文件副本，并以真实包重新验签。
以上不是完整章节通关、双 Hook 的实际战斗数值对比或公网续传测试。安装清单或锁中出现包名不能替代实际命中证据。

## 手选 PC 签名更新源

[AndroidModFeed](../../../launcher/ports/android/java/org/pal4/port/AndroidModFeed.java) 接受两个独立的 SAF 文件，与 [PC 的 signed_feed](../manager/manager.py) 一致：

1. 原始 UTF-8 JSON，最大 1 MiB；`id`、`version`、`sha256`（64 位小写十六进制）、`size`（正整数字节数，最大 64 MiB）、`url`（HTTPS）均必填。
2. 作者对上述**原始字节**计算的 64 字节 Ed25519 分离签名，不是十六进制文本。签名后不能再修改空白、编码或换行。

首次读取只用 ID 选择已安装、内置目录或单独批准的固定密钥，不信任签名清单自行声明的作者。通过原生验签后才允许访问 HTTPS。下载中断后重新选择相同文件可续传；服务器忽略 Range 时从头重写。完整缓存也要复核长度和 SHA-256。最多保留当前摘要和另外两份缓存，不作为已安装文件或生效记录。

更新包还需经原生包验签；包标识、版本、公钥、长度和摘要都应与签名清单一致，最终只生成候选预览。要安装或启用必须再经对应操作。离线 [AndroidModFeedContract](../../../launcher/ports/android/tests/AndroidModFeedContract.java) 包含固定公开验签向量与断点边界测试，不访问网络；它不能证明特定服务器或设备网络可用。
