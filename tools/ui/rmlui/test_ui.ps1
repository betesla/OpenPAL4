param(
    [Parameter(Mandatory=$true)][string]$BuildDirectory,
    [Parameter(Mandatory=$true)][string]$AssetDirectory,
    [Parameter(Mandatory=$true)][string]$OriginalDirectory,
    [string]$OutputDirectory,
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$toolRoot = $PSScriptRoot
$buildRoot = (Resolve-Path -LiteralPath $BuildDirectory).Path
$dataRoot = (Resolve-Path -LiteralPath $AssetDirectory).Path
$artifactRoot = Split-Path -Parent $dataRoot
if ($OutputDirectory) {
    if (Test-Path -LiteralPath $OutputDirectory) { throw 'Use a new output directory to preserve earlier evidence' }
    $artifactRoot = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
}
$logRoot = Join-Path $artifactRoot 'logs'
New-Item -ItemType Directory -Path $logRoot -Force | Out-Null
& $Python -m unittest discover -s (Join-Path $toolRoot '../../../game/tests/rmlui') -v
if ($LASTEXITCODE -ne 0) { throw 'Converter unit tests failed' }
& $Python (Join-Path $toolRoot 'verify_ui.py') --source $OriginalDirectory --output $dataRoot --receipt (Join-Path $logRoot 'conversion.json')
if ($LASTEXITCODE -ne 0) { throw 'Original XML conversion verification failed' }
$menuTests = Join-Path $buildRoot 'Release/pal4-rmlui-menu-tests.exe'
if (-not (Test-Path -LiteralPath $menuTests)) { $menuTests = Join-Path $buildRoot 'pal4-rmlui-menu-tests' }
& $menuTests $dataRoot 2>&1 | Tee-Object -FilePath (Join-Path $logRoot 'menu-views-original.log')
if ($LASTEXITCODE -ne 0) { throw 'Menu/Loading view contract failed against converted original resources' }
$executable = Join-Path $buildRoot 'Release/pal4-rmlui-gallery.exe'
if (-not (Test-Path -LiteralPath $executable)) { $executable = Join-Path $buildRoot 'pal4-rmlui-gallery' }
$receipts = @()
$manifest=Get-Content -LiteralPath (Join-Path $dataRoot 'manifest.json') -Raw | ConvertFrom-Json
$expectedControls=0
foreach($layout in $manifest.layouts){
    [xml]$document=Get-Content -LiteralPath (Join-Path $dataRoot $layout.rml) -Raw
    $expectedControls+=$document.SelectNodes('//*[@data-name]').Count
}
foreach ($profile in @('800x600', '1280x800', '1920x1080', '2560x1080')) {
    $profileLogs = Join-Path $logRoot $profile
    & $executable --data $dataRoot --self-test "--size=$profile" --logs $profileLogs --captures (Join-Path $artifactRoot "captures/$profile")
    if ($LASTEXITCODE -ne 0) { throw "Native UI test failed at $profile; see $profileLogs" }
    $receipt = Get-Content -LiteralPath (Join-Path $profileLogs "runtime-$profile.json") -Raw | ConvertFrom-Json
    if ($receipt.status -ne 'passed' -or $receipt.pages -ne $manifest.layouts.Count -or $receipt.controls -ne $expectedControls) { throw "Incomplete generated layout corpus at $profile" }
    $errors = Get-Content -LiteralPath (Join-Path $profileLogs 'rmlui-gallery.log') | Where-Object { $_ -match '^[0123]:' }
    if ($errors) { throw "RmlUi reported diagnostics at ${profile}: $errors" }
    $receipts += [PSCustomObject]@{ profile=$profile; pages=$receipt.pages; controls=$receipt.controls; interaction_checks=$receipt.interaction_checks; status=$receipt.status }
    & $Python (Join-Path $toolRoot 'compress_captures.py') (Join-Path $artifactRoot "captures/$profile")
    if ($LASTEXITCODE -ne 0) { throw 'Capture verification failed' }
}
$receipts | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $logRoot 'all-profiles.json') -Encoding utf8
$receipts | Format-Table
