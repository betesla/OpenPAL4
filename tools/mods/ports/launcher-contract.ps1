# Build just the production launcher bridge and the private AVD runner, not an APK.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Native,
    [Parameter(Mandatory)][string]$Deps,
    [Parameter(Mandatory)][string]$Ndk,
    [Parameter(Mandatory)][string]$BuildConfig,
    [Parameter(Mandatory)][string]$Out,
    [string]$Sdk=$env:ANDROID_HOME
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
if (Test-Path -LiteralPath $Out) {throw 'Use a fresh output directory'}
if (!(Test-Path -LiteralPath "$Native/libpal4_mod_adapter.a")) {throw 'Build the Android x86_64 host first'}
$repo=(Resolve-Path "$PSScriptRoot/../../..").Path
$launcher="$repo/launcher/ports/android"
$java="$launcher/java/org/pal4/port"
$jar="$Sdk/platforms/android-35/android.jar"
$tools="$Sdk/build-tools/35.0.0"
New-Item -ItemType Directory -Path "$Out/classes" | Out-Null
& "$env:JAVA_HOME/bin/javac.exe" -J-Xmx320m -encoding UTF-8 -classpath $jar -d "$Out/classes" `
    "$java/LauncherI18n.java" "$java/AndroidMods.java" "$java/AndroidModFiles.java" "$java/AndroidPlan.java" `
    "$java/AndroidStreamStore.java" "$launcher/tests/WorkPlanContract.java" $BuildConfig
& "$env:JAVA_HOME/bin/jar.exe" cf "$Out/contract.jar" -C "$Out/classes" .
& "$tools/d8.bat" --thread-count 2 --lib $jar --min-api 30 --output $Out "$Out/contract.jar"
& "$Ndk/toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe" --target=x86_64-none-linux-android30 `
    -std=c++20 -shared -fPIC -fvisibility=hidden "-I$repo" "-I$repo/game" "-I$Deps" `
    "$launcher/jni/launcher_mod_jni.cpp" "-L$Native" -lpal4_mod_adapter -lpal4_mod_core `
    -lpal4_mod_signatures -lpal4_mod_js -lpal4_mod_wasm -lz -llog -lm -latomic "-Wl,--no-undefined" `
    -o "$Out/libpal4_launcher.so"
