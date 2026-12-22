param([Parameter(Mandatory=$true)][string]$OutputDir)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
if (-not $env:RUNNER_TEMP) { throw 'RUNNER_TEMP is required' }
$work = Join-Path $env:RUNNER_TEMP ("openpal4-win-" + [guid]::NewGuid().ToString("N").Substring(0,8))
New-Item -ItemType Directory -Path $work | Out-Null
function Get-VerifiedDependency([string]$Url, [string]$File, [string]$Digest) {
    $path = Join-Path $work $File
    curl.exe -fsSL --retry 3 $Url -o $path
    if ($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath $path).Hash -ne $Digest) {
        throw "Cannot verify $File"
    }
    if ($File.EndsWith('.zip')) {
        Expand-Archive -LiteralPath $path -DestinationPath "$work/$([IO.Path]::GetFileNameWithoutExtension($File))"
    }
}
Get-VerifiedDependency 'https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-VC.zip' 'sdl.zip' 'af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e'
Get-VerifiedDependency 'https://github.com/libsdl-org/SDL_mixer/releases/download/release-2.8.1/SDL2_mixer-devel-2.8.1-VC.zip' 'mixer.zip' '12dc2bb724afaf19bcc23fdd7e6fcdcf40274edf13b8c6ec3723089a72537832'
Get-VerifiedDependency 'https://github.com/mpv-player/mpv/releases/download/v0.42.0/libmpv-v0.42.0-x86_64-w64-mingw32-lgpl.zip' 'mpv.zip' '8e5f77430efc53ef175804ba6618527e3af0448a0dcabf04d3cc72659d1a6fce'
Get-VerifiedDependency 'https://sdk.lunarg.com/sdk/download/1.4.363.0/windows/vulkansdk-windows-X64-1.4.363.0.exe' 'sdk.exe' '94a82d378f7a5e3e54c9db7d2fb7016af136e14ac0a18dbf0f2f67a36352d141'
$env:VULKAN_SDK = "$work\Vulkan"
& "$work\sdk.exe" --root $env:VULKAN_SDK --accept-licenses --default-answer --confirm-command install copy_only=1 | Out-Host
if ($LASTEXITCODE -ne 0 -or !(Test-Path "$env:VULKAN_SDK/Bin/glslc.exe")) { throw 'Vulkan SDK installation failed' }
$env:PAL4_SDL2_ROOT = "$work/sdl/SDL2-2.32.10"
$env:PAL4_SDL_MIXER_ROOT = "$work/mixer/SDL2_mixer-2.8.1"
$env:PAL4_MPV_ROOT = "$work/mpv"
# mpv ships a MinGW import library. Generate the MSVC equivalent from its DLL exports.
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$version = (Get-Content "$vs/VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt" -Raw).Trim()
$bin = "$vs/VC/Tools/MSVC/$version/bin/Hostx64/x64"
$exports = & "$bin/dumpbin.exe" /nologo /exports "$work/mpv/libmpv-2.dll" | ForEach-Object {
    if ($_ -match '^\s*\d+\s+[0-9A-F]+\s+[0-9A-F]+\s+(mpv_\w+)') { $Matches[1] }
}
if ($LASTEXITCODE -ne 0 -or $exports -notcontains 'mpv_create') { throw 'Invalid libmpv exports' }
@('LIBRARY libmpv-2.dll', 'EXPORTS') + $exports | Set-Content "$work/mpv/mpv.def" -Encoding ascii
& "$bin/lib.exe" /nologo /machine:x64 "/def:$work/mpv/mpv.def" "/out:$work/mpv/mpv.lib"
if ($LASTEXITCODE -ne 0) { throw 'mpv.lib generation failed' }
$build = Join-Path $work 'build'
New-Item -ItemType Directory -Force -Path $build,$OutputDir | Out-Null
$arguments = @('-S', "$repo/game/ports/windows_vulkan", '-B', $build, '-G', 'Visual Studio 17 2022', '-A', 'x64',
    '-DBUILD_TESTING=OFF', '-DPAL4_VULKAN_PLAYER=ON', '-DPAL4_VULKAN_SCENE=ON', '-DPAL4_VULKAN_SDL=ON',
    '-DPAL4_VULKAN_RMLUI=ON', '-DPAL4_VULKAN_LIBRW=ON', "-DSDL2_DIR=$env:PAL4_SDL2_ROOT/cmake",
    "-DPAL4_SDL_MIXER_ROOT=$env:PAL4_SDL_MIXER_ROOT", "-DPAL4_MPV_ROOT=$env:PAL4_MPV_ROOT")
& cmake @arguments
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
& cmake --build $build --config Release --target pal4-windows-vulkan --parallel 2
if ($LASTEXITCODE -ne 0) { throw 'CMake build failed' }
$runtime = Join-Path $build 'Release'
$files = @('pal4-windows-vulkan.exe','SDL2.dll','SDL2_mixer.dll','libxmp.dll','LICENSE.xmp.txt',
    'atomic_basic.vert.spv','atomic_basic.frag.spv','combat_oldtv.frag.spv','scene_invert.frag.spv','scene_blur.frag.spv')
foreach ($file in $files) {
    $source = Join-Path $runtime $file
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) { throw "Missing runtime file: $source" }
    Copy-Item -LiteralPath $source -Destination $OutputDir -Force
}
$mpv = @(Get-ChildItem -LiteralPath $runtime -File | Where-Object { $_.Name -in @('libmpv-2.dll','mpv-2.dll') })
if ($mpv.Count -ne 1) { throw 'Expected exactly one libmpv runtime DLL' }
Copy-Item -LiteralPath $mpv[0].FullName -Destination $OutputDir -Force
Copy-Item -LiteralPath "$work/mpv/LICENSE.LGPL","$repo/LICENSE","$repo/docs/THIRD_PARTY_NOTICES.md" -Destination $OutputDir
Copy-Item -LiteralPath "$env:PAL4_SDL2_ROOT/LICENSE.txt" -Destination "$OutputDir/LICENSE.SDL2.txt"
Copy-Item -LiteralPath "$env:PAL4_SDL_MIXER_ROOT/LICENSE.txt" -Destination "$OutputDir/LICENSE.SDL2_mixer.txt"
Get-ChildItem $OutputDir -File | Sort-Object Name | ForEach-Object {
    "{0}  {1}" -f (Get-FileHash -LiteralPath $_.FullName).Hash.ToLowerInvariant(),$_.Name
} | Set-Content "$OutputDir/SHA256SUMS.txt" -Encoding ascii
