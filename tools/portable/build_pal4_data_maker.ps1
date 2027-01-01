param(
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [Parameter(Mandatory=$true)][string]$UiExporter,
    [string]$FontDirectory,
    [string]$Python = 'python'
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
# Only explicitly supplied, distribution-cleared fonts may enter a release.
if ($FontDirectory) {
    foreach ($face in 'libian', 'lisu', 'simhei', 'stxingkai') {
        $font = Get-Item -LiteralPath (Join-Path $FontDirectory "pal4-$face.ttf")
        $argsList += @('--add-data', "$($font.FullName):hd-fonts")
    }
}
New-Item -ItemType Directory -Force $out | Out-Null
& $Python -m PyInstaller @argsList (Join-Path $PSScriptRoot 'pal4_data_maker.pyw')
if ($LASTEXITCODE -ne 0) { throw 'Maker build failed' }
