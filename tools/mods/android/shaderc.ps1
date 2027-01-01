# Build the NDK's own shader compiler without editing the SDK. Windows cmd's
# echo writes quoted MRI lines and cd alone does not switch drives.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Ndk,
    [Parameter(Mandatory)][string]$OutputRoot,
    [Parameter(Mandatory)][string]$ModDeps,
    [ValidateSet('arm64-v8a','x86_64','armeabi-v7a','x86')][string]$Abi='arm64-v8a',
    [ValidateRange(1,10)][int]$Jobs=4
)
$ErrorActionPreference='Stop'
$ndkRoot=(Resolve-Path -LiteralPath $Ndk).Path
$bin="$ndkRoot/toolchains/llvm/prebuilt/windows-x86_64/bin"
$source="$ndkRoot/sources/third_party/shaderc".Replace('\','/')
$build=[IO.Path]::GetFullPath($OutputRoot).Replace('\','/')
$target=[IO.Path]::GetFullPath("$ModDeps/android/$Abi")
$objects="$build/obj/local/$Abi"
New-Item -ItemType Directory -Force -Path $build,$target | Out-Null
Push-Location -LiteralPath $source
try {
    & "$ndkRoot/ndk-build.cmd" "-j$Jobs" NDK_PROJECT_PATH=. "APP_BUILD_SCRIPT=$source/Android.mk" "NDK_OUT=$build/obj" "NDK_LIBS_OUT=$build/libs" "APP_ABI=$Abi" APP_STL=c++_shared APP_PLATFORM=android-26 APP_OPTIM=release APP_SHORT_COMMANDS=true "$objects/combine.ar"
    if ($LASTEXITCODE) { throw "NDK build failed: $LASTEXITCODE" }
} finally { Pop-Location }
Push-Location -LiteralPath $objects
try {
    $commands=(Get-Content -LiteralPath combine.ar).Replace('"','')
    $commands | & "$bin/llvm-ar.exe" -M
    if ($LASTEXITCODE) { throw "Combining NDK shader libraries failed" }
    & "$bin/llvm-strip.exe" --strip-debug -o "$target/libshaderc_combined.a" libshaderc_combined.a
    if ($LASTEXITCODE) { throw "Stripping shader compiler failed" }
} finally { Pop-Location }
Get-FileHash -LiteralPath "$target/libshaderc_combined.a"
