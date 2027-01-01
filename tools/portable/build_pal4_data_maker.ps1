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
# The team fonts are supplied for non-commercial distribution only.
if ($WithoutBundledFonts -and $FontDirectory) {
    throw 'Choose either -WithoutBundledFonts or -FontDirectory, not both.'
}
if (-not $WithoutBundledFonts) {
    if (-not $FontDirectory) { $FontDirectory = Join-Path $root 'hd-fonts' }
    Write-Host "Bundling fonts for non-commercial use from $FontDirectory"
    foreach ($face in 'libian', 'lisu', 'simhei', 'stxingkai') {
        $font = Get-Item -LiteralPath (Join-Path $FontDirectory "pal4-$face.ttf")
        if ($font.PSIsContainer -or $font.Length -lt 1024) {
            throw "Missing or incomplete font file: $font"
        }
        $argsList += @('--add-data', "$($font.FullName):hd-fonts")
    }
}
New-Item -ItemType Directory -Force $out | Out-Null
& $Python -m PyInstaller @argsList (Join-Path $PSScriptRoot 'pal4_data_maker.pyw')
if ($LASTEXITCODE -ne 0) { throw 'Maker build failed' }
