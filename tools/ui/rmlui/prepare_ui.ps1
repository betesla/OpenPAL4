param(
    [Parameter(Mandatory=$true)][string]$UiPackage,
    [Parameter(Mandatory=$true)][string]$Exporter,
    [Parameter(Mandatory=$true)][string]$ArtifactDirectory,
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$sourcePackage = (Resolve-Path -LiteralPath $UiPackage).Path
$exportTool = (Resolve-Path -LiteralPath $Exporter).Path
$artifactRoot = [System.IO.Path]::GetFullPath($ArtifactDirectory)
$sourceRoot = Join-Path $artifactRoot 'original'
$dataRoot = Join-Path $artifactRoot 'data'
$logRoot = Join-Path $artifactRoot 'logs'
New-Item -ItemType Directory -Path $logRoot -Force | Out-Null
& $exportTool $sourcePackage $sourceRoot
if ($LASTEXITCODE -ne 0) { throw 'UI package export failed' }
& $Python (Join-Path $PSScriptRoot 'convert_ui.py') --source $sourceRoot --output $dataRoot
if ($LASTEXITCODE -ne 0) { throw 'UI XML conversion failed' }
& $Python (Join-Path $PSScriptRoot 'verify_ui.py') --source $sourceRoot --output $dataRoot --receipt (Join-Path $logRoot 'conversion.json')
if ($LASTEXITCODE -ne 0) { throw 'UI conversion verification failed' }
[PSCustomObject]@{
    ui_package_sha256=(Get-FileHash -LiteralPath $sourcePackage -Algorithm SHA256).Hash.ToLowerInvariant()
    ui_package_bytes=(Get-Item -LiteralPath $sourcePackage).Length
    manifest=(Join-Path $dataRoot 'manifest.json')
} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $logRoot 'source-package.json') -Encoding utf8
