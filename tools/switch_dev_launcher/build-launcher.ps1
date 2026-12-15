[CmdletBinding()]
param(
    [ValidateSet('elf','nro')][string]$Action='elf',
    [string]$OutputRoot=(Join-Path $PSScriptRoot '../../output/switch-dev-launcher'),
    [string]$UpdateBaseUrl='',
    [string]$UpdateManifestUrl='',
    [string]$UpdateArtifactUrl='',
    [string]$UpdatePublicKey=''
)
$ErrorActionPreference='Stop'
$source=(& wsl.exe -e wslpath -u $PSScriptRoot).Trim()
$toolchain=(& wsl.exe -e wslpath -u (Join-Path $PSScriptRoot '../../game/ports/switch/switch-toolchain.cmake')).Trim()
$output=(& wsl.exe -e wslpath -u ([IO.Path]::GetFullPath($OutputRoot))).Trim()
if($LASTEXITCODE){throw 'WSL path conversion failed'}
$configure=@('env','DEVKITPRO=/opt/devkitpro','cmake','-S',$source,'-B',$output,"-DCMAKE_TOOLCHAIN_FILE=$toolchain",'-DCMAKE_BUILD_TYPE=RelWithDebInfo')
$configure+=@("-DP4DEV_UPDATE_BASE_URL=$UpdateBaseUrl","-DP4DEV_UPDATE_MANIFEST_URL=$UpdateManifestUrl",
              "-DP4DEV_UPDATE_ARTIFACT_URL=$UpdateArtifactUrl","-DP4DEV_UPDATE_PUBLIC_KEY=$UpdatePublicKey")
& wsl.exe -e @configure
if($LASTEXITCODE){throw 'Launcher configure failed'}
$target=if($Action -eq 'nro'){'pal4_dev_launcher_nro'}else{'pal4_dev_launcher'}
$build=@('env','DEVKITPRO=/opt/devkitpro','cmake','--build',$output,'--target',$target,'-j','2')
& wsl.exe -e @build
if($LASTEXITCODE){throw 'Launcher build failed'}
