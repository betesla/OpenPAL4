# 构建 OpenPAL4 鸿蒙 HAP（前台运行，脚本结束即退出；任何失败返回非零退出码）
# hvigor 的 PackageHap 会 spawn java，必须原生设置 JAVA_HOME 指向 DevEco 自带 JBR。
# 本脚本不写入签名信息：签名由用户在 DevEco Studio 中完成。
# 用法：
#   build.ps1                              # debug 构建（默认 -Target pc，-O0 -g）
#   build.ps1 -BuildMode release            # release 构建（CMake Release 优化）
#   build.ps1 -Target mobile                # 手机/平板目标（与 pc 权限声明一致，均无需 ACL）
#   build.ps1 -Target pc -PrepareOnly       # 仅切换 module.json5 变体，不编译（供 DevEco GUI 构建前使用）
#   build.ps1 -UiDir "F:\pal4_harmony\ui"   # 同时从准备好的高清 UI 目录生成 ui.tsv 清单
#
# Build variants (see ../../README.md "构建变体与后台保活权限"):
#   pc / mobile : both declare only KEEP_BACKGROUND_RUNNING + dataTransfer;
#                 no KEEP_BACKGROUND_RUNNING_SYSTEM ACL and no taskKeeping.
#                 Download uses MODE_DATA_TRANSFER; install uses transient suspend task.

param(
    [ValidateSet("debug", "release")]
    [string]$BuildMode = "debug",
    [ValidateSet("pc", "mobile")]
    [string]$Target = "pc",
    [switch]$PrepareOnly,
    [string]$UiDir = "",
    [string]$Python = ""
)

$ErrorActionPreference = "Continue"
$started = Get-Date
function Fail([string]$message) {
    Write-Host "ERROR: $message" -ForegroundColor Red
    exit 1
}

$DEVECO_HOME = @(
    $env:DEVECO_HOME,
    "C:\Program Files\Huawei\DevEco Studio",
    "D:\Program Files\Huawei\DevEco Studio"
) | Where-Object { $_ -and (Test-Path (Join-Path $_ "tools\hvigor\bin\hvigorw.bat")) } | Select-Object -First 1
if (-not $DEVECO_HOME) { Fail "DevEco Studio not found" }

$env:DEVECO_HOME = $DEVECO_HOME
$env:DEVECO_SDK_HOME = "$DEVECO_HOME\sdk"
$env:JAVA_HOME = "$DEVECO_HOME\jbr"
$env:PATH = "$DEVECO_HOME\tools\node;$DEVECO_HOME\tools\hvigor\bin;$env:JAVA_HOME\bin;$env:PATH"

Set-Location $PSScriptRoot

$PYTHON = $Python
if (-not $PYTHON) {
    $PYTHON = @(
        $env:PYTHON,
        (Get-Command python -ErrorAction SilentlyContinue).Source,
        (Get-Command python3 -ErrorAction SilentlyContinue).Source,
        "F:\BuildEnv\Python\python.exe"
    ) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
}
if (-not $PYTHON) { Fail "python is required to prepare project configs and Steam indexes (pass -Python <path>)" }
$PREPARE = Join-Path $PSScriptRoot "..\..\..\..\tools\portable\prepare_harmonyos_app.py"
if (-not (Test-Path $PREPARE)) { Fail "missing prepare script: $PREPARE" }
if ($UiDir) {
    & $PYTHON $PREPARE --ui-dir $UiDir
} else {
    & $PYTHON $PREPARE
}
if ($LASTEXITCODE -ne 0) { Fail "project preparation failed with exit code $LASTEXITCODE" }

# 按目标设备生成 entry/src/main/module.json5（模板均入库，生成物不单独维护）
$MODULE_TEMPLATE = Join-Path $PSScriptRoot "entry\src\main\module.json5.$Target.template"
$MODULE_CONFIG = Join-Path $PSScriptRoot "entry\src\main\module.json5"
if (-not (Test-Path $MODULE_TEMPLATE)) { Fail "missing module.json5 template: $MODULE_TEMPLATE" }
Copy-Item -LiteralPath $MODULE_TEMPLATE -Destination $MODULE_CONFIG -Force
Write-Host "==> module.json5 target=$Target (template=$([System.IO.Path]::GetFileName($MODULE_TEMPLATE)))" -ForegroundColor Cyan
if ($PrepareOnly) {
    Write-Host "==> PrepareOnly: module.json5 switched, hvigor skipped." -ForegroundColor Green
    exit 0
}

& "$DEVECO_HOME\tools\hvigor\bin\hvigorw.bat" --stop-daemon 2>&1 | Out-Null

Write-Host "==> Building OpenPAL4 HarmonyOS HAP in $PSScriptRoot (buildMode=$BuildMode, target=$Target)"
& "$DEVECO_HOME\tools\hvigor\bin\hvigorw.bat" --mode module -p module=entry@default -p buildMode=$BuildMode assembleHap --watch false --analyze=normal 2>&1
$buildCode = $LASTEXITCODE

& "$DEVECO_HOME\tools\hvigor\bin\hvigorw.bat" --stop-daemon 2>&1 | Out-Null
if ($buildCode -ne 0) { Fail "hvigor assembleHap failed with exit code $buildCode" }

$OUT_DIR = Join-Path $PSScriptRoot "entry\build\default\outputs\default"
$HAP = Join-Path $OUT_DIR "entry-default-signed.hap"
if (-not (Test-Path $HAP)) { $HAP = Join-Path $OUT_DIR "entry-default-unsigned.hap" }
if (-not (Test-Path $HAP)) { Fail "HAP not found in $OUT_DIR" }
$artifact = Get-Item $HAP
if ($artifact.LastWriteTime -lt $started.AddSeconds(-1)) {
    Fail "HAP is stale (not produced by this build): $HAP"
}
Write-Host "==> HAP ready: $HAP ($($artifact.Length) bytes)" -ForegroundColor Green
exit 0
