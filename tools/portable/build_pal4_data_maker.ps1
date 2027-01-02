param(
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [Parameter(Mandatory=$true)][string]$UiExporter,
    [string]$FontDirectory,
    [string]$Python = 'python',
    [switch]$WithoutBundledFonts
)
$ErrorActionPreference = 'Stop'
$out = [IO.Path]::GetFullPath($OutputDirectory)
$exporter = Get-Item -LiteralPath $UiExporter
if ($exporter.Name -ne 'pal4-rmlui-export.exe') { throw 'Expected pal4-rmlui-export.exe' }
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$assets = "$root/assets/rmlui"
$argsList = @('--noconfirm', '--onefile', '--windowed', '--name', 'OpenPAL4DataMaker',
    '--paths', "$root/tools/ui/rmlui", '--add-binary', "$($exporter.FullName):.",
    '--add-data', "$assets/layouts:assets/rmlui/layouts", '--add-data', "$assets/hd:assets/rmlui/hd",
    '--workpath', (Join-Path $out 'build'), '--distpath', (Join-Path $out 'dist'), '--specpath', $out)
# Do not redistribute local development fonts by default.
if ($WithoutBundledFonts -and $FontDirectory) {
    throw 'Choose either -WithoutBundledFonts or -FontDirectory, not both.'
}
if ($FontDirectory) {
    Write-Host "Bundling fonts from $FontDirectory. Verify redistribution rights separately."
    $fontPaths = @()
    foreach ($face in 'libian', 'lisu', 'simhei', 'stxingkai') {
        $font = Get-Item -LiteralPath (Join-Path $FontDirectory "pal4-$face.ttf")
        $fontPaths += $font.FullName
        $argsList += @('--add-data', "$($font.FullName):hd-fonts")
    }
    $check = @'
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
from hd_ui import validate_font
for path in sys.argv[2:]:
    validate_font(Path(path))
'@
    & $Python -c $check $PSScriptRoot @fontPaths
    if ($LASTEXITCODE -ne 0) { throw 'Cannot load bundled HD fonts' }
}
New-Item -ItemType Directory -Force $out | Out-Null
& $Python -m PyInstaller @argsList (Join-Path $PSScriptRoot 'pal4_data_maker.pyw')
if ($LASTEXITCODE -ne 0) { throw 'Maker build failed' }
