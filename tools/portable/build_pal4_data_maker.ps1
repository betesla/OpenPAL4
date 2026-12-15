param(
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [Parameter(Mandatory=$true)][string]$PreparedHdUi,
    [string]$Python = 'python'
)
$ErrorActionPreference='Stop'
$out=[IO.Path]::GetFullPath($OutputDirectory)
$ui=(Resolve-Path -LiteralPath $PreparedHdUi).Path
New-Item -ItemType Directory -Force $out | Out-Null
$validator='import sys; from pal4_data_package import validate_prepared_hd_ui; validate_prepared_hd_ui(sys.argv[1])'
Push-Location -LiteralPath $PSScriptRoot
try {
    & $Python -c $validator $ui
    if($LASTEXITCODE -ne 0){throw 'Invalid prepared HD UI deployment'}
    $argsList = @('--noconfirm','--onefile','--windowed','--name','OpenPAL4DataMaker','--add-data',"$($ui):prepared-hd-ui",'--workpath',(Join-Path $out 'build'),'--distpath',(Join-Path $out 'dist'),'--specpath',$out,(Join-Path $PSScriptRoot 'pal4_data_maker.pyw'))
    & $Python -m PyInstaller @argsList
    if($LASTEXITCODE -ne 0){throw 'Maker build failed'}
} finally { Pop-Location }
