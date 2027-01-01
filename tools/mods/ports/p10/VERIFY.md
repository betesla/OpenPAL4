# P10.7 · 冻结后的双端验证

目标是证明**另一个作者只用公开包格式、数据、TS 或 Wasm，无须重编引擎**。这不是作品移植清单，也不分发探针、签名私钥或原游戏数据。接口和限制见 [P10 作者手册](README.md)。测试驱动有意使用独立目录、既有自动输入和诊断设施，不是给 MOD 开放文件系统或写档接口。

## 1. 先封存，再制包

从独立工作树根运行。先按 [P9](../P9.md) 建立双端构建、插桩与绑定环境，使用本次 P10 的产物和**上一次冻结版的函数目录**为兼容基线。所有目录参数传绝对路径，输出必须在工作树外。编译和游戏串行调度，所有平台合计并行数 ≤10。使用 Python 3.11+（勿加 `-O`）、Node、TypeScript 和支持 wasm32 的 clang。PC 运行目录要保留依赖 DLL 和资源。

- `$p`：全新验证根；`$lab`：独立的快速盘输出根。`$exe`：PC 玩家；`$vm`：同版 PC CLI 和桥；`$x86`：Android x86_64 原生测试目标目录。`$apk`：只内置基础包的 ARM64 APK。
- `$surface`：通过语义检查的函数目录，`$compat`：同版本兼容报告。`$sdkZip`：`tools/mods/sdk/assemble.py assemble` 及 `verify` 已验证的 SDK；`$bindings`：本次 `test_capabilities.py` 输出的 sdk 子目录。
- `$base` 是只有官方基础包的签名配置目录（含 library、trust.json、profile.json），`$data` 是合法的原始 gamedata。`$slot` 取 M01/1 场外、剧情 10600、1001 单独上场、90 经验/60 文的原始槽，SHA256 为 `4cd96e5c27d1426296156027511984abeaee573a5eb0f3e3669409f4e7760317`。不要以同剧情的 1003 领队槽代替。
- `$clang` 为 NDK clang 路径。`$adb`、`$serial`、`$avd` 为已开机的隔离 Android 模拟器的 adb 路径、emulator-N 和 AVD 名；`$libcxx` 为匹配的 x86_64 libc++_shared.so。

```powershell
$q = 'tools/mods/ports/p10'
$freeze = 'tools/mods/ports/p8/freeze.py'
python -B $freeze freeze --out "$p/frozen" --player $exe --bridge "$vm/pal4_combat_host.dll" `
  --host "$vm/pal4_mod.exe" --apk $apk --native "$x86/pal4_mod" --sdk $sdkZip `
  --catalog "$surface/functions.json" --bindings $bindings --compatibility $compat
if ($LASTEXITCODE) { throw '封存失败，禁止继续' }
```

封存会核对 CLI 工具源、同目录桥、APK 的基础索引和三个 ARM64 库，记录源文件及副本，后续每个阶段前后都重新检查。不要覆盖已封存的产物。制包阶段在 `$p/release` 生成本地密钥和多套独立签名配置，不把该目录提交到源码库。重复实验可统一使用 `--suite retest` 和新的私有目录。

## 2. PC：原游戏进程、真实遭遇与存档

若保留上次冻结版的无玩法包回放，将 `$previous` 指向其 `roster/classic` 目录。提供后还会要求不同玩家二进制、相同原始槽/锁/角色、两次胜利返回、完整 combat-inputs.jsonl 逐字节一致。若无历史回放只能作本版对照。

```powershell
$history = @()
if ($previous) { $history = @('--previous',$previous) }
$common = @('--root',$p,'--lab',$lab,'--slot',$slot,'--base',$base,
            '--data',$data,'--exe',$exe,'--clang',$clang)
$stages = 'build snapshotTS fixtures spawns cold combined warm worldOff flat rate off both classic six snapshotWasm snapshotBad clones rollback managed content'
foreach ($stage in $stages.Split(' ')) {
    if ($stage -eq 'warm') {
        # 比击败时的 UTC 截止时间再晚一点，避免机器快慢改变复测结论。
        $trace = (Get-Content "$lab/release/cold/receipt.json" -Raw -Encoding utf8 | ConvertFrom-Json).trace
        $timer = $trace | Where-Object { $_ -match 'world\.spawn\.observe .*desired=0 timer=\d+' } | Select-Object -First 1
        if (-not $timer) { throw '冷启动需要在 45 秒冷却内，检查现场计时' }
        $remain = [long]($timer -replace '.*timer=','') - [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()
        if ($remain -gt 0) { Start-Sleep -Milliseconds ($remain + 100) }
    }
    python -B "$q/release.py" @common $stage
    if ($LASTEXITCODE) { throw "未通过：$stage" }
}
python -B "$q/verify.py" @history --root $p --lab $lab --output "$p/pc-proof.json"
if ($LASTEXITCODE) { throw 'PC 证据不一致' }
```

每次启动重新枚举显示器，要求当前有 3840×2160 测试屏幕，使用私有配置、测试屏幕策略和独立槽副本。`--inspect` 只等冷读档观察点，不把该进程当作完整胜利；其余战斗要有胜利及返回场景证据。`snapshotTS` 必须先于 `fixtures`，`cold` 紧跟 `spawns`。拔插比较只读**同一份**战后 31.dat；不得把四次独立战斗的差别算成拔插效果。

|验收|验证内容|
|---|---|
|P10.0|同表别字段可组合；同字段冲突、字段错型均保留旧锁；双 2501 初始 30 HP，改表后 42 HP，额外经验只归入作者层。注册新表行不等于新怪上场。|
|P10.1–2|六人对两敌；TS/Wasm 决策、施加/叠层/生效/驱散、非法目标退回原战斗、接管胜利。|
|P10.3|两个签名来源，交易、配方、装备、药品。重新启动后读取准备档，穿戴对照差 23/11/6，消耗一次增加 90/25/5。|
|P10.4|从实际参战名反查新增实例；死亡后的冷却时间写盘，同档期限前隐藏、过期后恢复，不挂包也可读。|
|P10.5–6|基础胜利与私有奖励分开；按战斗票据核对分层记录、派生值和物品数量。坏的奖励批次整体回滚，不影响原胜利。基础、仅固定、仅倍率、全部的经验依次 120/152/138/189。|

## 3. Android：相同包和原生合约

```powershell
$checks = "$p/avd/rules-parity/checks.json"
New-Item -ItemType Directory -Force (Split-Path $checks) | Out-Null
python -B "$q/android.py" --root $p --native $x86 --libcxx $libcxx --adb $adb `
  --serial $serial --avd $avd --output $checks
if ($LASTEXITCODE) { throw 'Android 双端对照失败' }
python -B "$q/verify.py" @history --root $p --lab $lab --android $checks --clang $clang --output "$p/proof.json"
if ($LASTEXITCODE) { throw '总验收失败' }
python -B $freeze verify --out "$p/frozen"
```

总验收的 `--clang` 选项还会在外部临时目录解压封存 SDK，去掉开发树的 PYTHONPATH、NODE_PATH 和 PAL4_* 环境配置，只使用 SDK 自带的 TypeScript、指定 clang 与冻结 CLI。分别重建增量数据库、奖励 TS、战斗 TS、战斗 Wasm 四个签名包，要求与现场测试使用的 p4mod 逐字节相同。

在指定 AVD 的临时目录运行 11 组原生测试、19 套配置（含两套拒绝用例）。对比两端能力、整份锁、激活结果、服务调用收发和失败时旧锁。ARM64 APK 的编译、封存与 Android x86_64 代码执行是不同证据；这不等于 ARM64 手机上实测战斗画面、触控或性能，也不等于全剧通关回归。

## 补验：直接从原游戏读库

额外运行 `PAL4_DATABASE_ORIGINAL_TEST`，不修改封存的玩家、宿主和 SDK。在 x64 VS 开发者 PowerShell、工作树根运行以下命令，`$deps` 为 nlohmann/json.hpp 的父包含根。仅从外部数据目录读取原库。断言新怪 2798、新物品 3290、新配方 8190 可查，原奖与增量归属正确；卸载后重新读库，物品 3290 不再存在。这里验证的是数据注册，不代表 2798 已在野外出现。

```powershell
$wt = (Get-Location).Path
$src = 'original_database package package_archive package_archive_index package_tea package_name_crc'.Split(' ') |
  ForEach-Object { "$wt/game/core/resources/$_.cpp" }
Push-Location $p
try {
    cl.exe /nologo /EHsc /utf-8 /std:c++20 /MD /Od /bigobj /DPAL4_DATABASE_ORIGINAL_TEST `
      "/I$wt/game" "/I$wt/game/third_party/unicode-cp936" "/I$deps" "/I$wt/game/third_party/minilzo-2.09" `
      "$wt/game/tests/mods/database_rules_tests.cpp" "$wt/game/core/base/gbk.cpp" @src `
      "$wt/game/third_party/minilzo-2.09/minilzo.c" /Fedatabase_live.exe
    if ($LASTEXITCODE) { throw '读库测试构建失败' }
    & "$p/database_live.exe" $data
    if ($LASTEXITCODE) { throw '读库测试失败' }
} finally { Pop-Location }
```
