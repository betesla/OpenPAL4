param(
    [Parameter(Mandatory=$true)][string]$BuildDirectory,
    [Parameter(Mandatory=$true)][string]$GameRoot,
    [Parameter(Mandatory=$true)][string]$AssetDirectory,
    [Parameter(Mandatory=$true)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$buildRoot = (Resolve-Path -LiteralPath $BuildDirectory).Path
$gameDirectory = (Resolve-Path -LiteralPath $GameRoot).Path
$assetRoot = (Resolve-Path -LiteralPath $AssetDirectory).Path
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Use a new evidence directory to avoid stale receipts' }
$outputRoot = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$exe = Join-Path $buildRoot 'Release/pal4_native_rmlui_menu_tests.exe'
$savedPreference = $ErrorActionPreference
try {
    # Windows PowerShell turns native stderr into error records. Preserve them
    # in the failure log and judge the executable by its actual exit code.
    $ErrorActionPreference = 'Continue'
    & $exe $gameDirectory $assetRoot (Join-Path $outputRoot 'native') 2>&1 |
        Tee-Object -FilePath (Join-Path $outputRoot 'stdout.log') -ErrorAction Stop
    $testExitCode = $LASTEXITCODE
} finally { $ErrorActionPreference = $savedPreference }
if ($testExitCode -ne 0) { throw "Native RmlUi controller test failed with exit code $testExitCode" }
$receipt = Get-Content -LiteralPath (Join-Path $outputRoot 'native/receipt.json') -Raw | ConvertFrom-Json
if ($receipt.status -ne 'passed' -or -not $receipt.legacy_main_hidden -or
    -not $receipt.real_renderware_device -or -not $receipt.load_rows_and_return -or
    -not $receipt.about_and_return -or -not $receipt.rmlui_loading_progress_and_reopen -or
    -not $receipt.legacy_loading_not_created -or -not $receipt.rmlui_about -or
    $receipt.about_records -ne 16 -or -not $receipt.legacy_about_not_created -or
    -not $receipt.rmlui_load_confirmation_cancel_reopen_confirm -or -not $receipt.rmlui_load_list -or
    -not $receipt.legacy_load_not_created -or $receipt.load_pages_tested -ne 10 -or
    -not $receipt.load_empty_slot_ignored -or -not $receipt.load_thumb_and_focus_cancel) { throw 'Incomplete native controller receipt' }
$diagnostics = Get-Content -LiteralPath (Join-Path $outputRoot 'native/rmlui.log') |
    Where-Object { $_ -match '^[0123]:' }
if ($diagnostics) { throw "RmlUi diagnostics: $diagnostics" }
$receipt | Add-Member -NotePropertyName rmlui_diagnostics_clean -NotePropertyValue $true
$receipt | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $outputRoot 'acceptance.json') -Encoding utf8
$receipt
