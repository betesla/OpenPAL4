# Isolated P8 emulator verification; never uninstall or replace the target APK.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Serial,
    [Parameter(Mandatory)][string]$BuildRoot,
    [Parameter(Mandatory)][string]$Scratch,
    [Parameter(Mandatory)][string]$Fixture,
    [string]$Sdk=$env:ANDROID_HOME,
    [string]$KeyStore="$env:USERPROFILE/.android/debug.keystore"
)
$ErrorActionPreference="Stop"
$PSNativeCommandUseErrorActionPreference=$true
if ($Serial -notmatch '^emulator-[0-9]+$') {throw 'Private emulator required'}
$target='org.pal4.port.vkmods.p8'
$adb="$Sdk/platform-tools/adb.exe"
$test="$target.storagecontract"
if ((& $adb -s $Serial shell pm list packages --user 0 $test) -contains "package:$test") {throw 'Existing instrumentation package is not owned by this run'}
if (-not ((& $adb -s $Serial shell pm list packages --user 0 $target) -contains "package:$target")) {throw 'Install the dedicated P8 target first'}
New-Item -ItemType Directory -Path $Scratch,"$Scratch/classes","$Scratch/dex" | Out-Null
# The existing signed feed/upgrade/rollback contract runs against the P8 app.
& "$PSScriptRoot/../p7/test-branches.ps1" -Serial $Serial -BuildRoot $BuildRoot -Scratch "$Scratch/branches" -Fixture $Fixture -Sdk $Sdk -KeyStore $KeyStore -TargetPackage $target
$base="$Sdk/platforms/android-35/android.jar"
$lib="$BuildRoot/app/intermediates/javac/release/compileReleaseJavaWithJavac/classes"
$bt="$Sdk/build-tools/35.0.0"
@"
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$test">
  <uses-sdk android:minSdkVersion="30" android:targetSdkVersion="35" />
  <application android:testOnly="true" android:allowBackup="false" />
  <instrumentation android:name="org.pal4.port.ModContentP8Contract" android:targetPackage="$target" />
</manifest>
"@ | Set-Content "$Scratch/AndroidManifest.xml" -Encoding utf8NoBOM
$tests="$PSScriptRoot/../../../../launcher/ports/android/tests"
& javac -encoding UTF-8 -classpath "$base;$lib" -d "$Scratch/classes" "$tests/ModContentP8Contract.java" "$tests/AndroidContentSnapshotContract.java" "$tests/LeaseProcessProbe.java"
& jar cf "$Scratch/tests.jar" -C "$Scratch/classes" .
& "$bt/d8.bat" --thread-count 1 --min-api 30 --lib $base --classpath $lib --output "$Scratch/dex" "$Scratch/tests.jar"
& "$bt/aapt2.exe" link -I $base --manifest "$Scratch/AndroidManifest.xml" -o "$Scratch/test.apk"
& jar uf "$Scratch/test.apk" -C "$Scratch/dex" classes.dex
& "$bt/zipalign.exe" -f 4 "$Scratch/test.apk" "$Scratch/aligned.apk"
& "$bt/apksigner.bat" sign --ks $KeyStore --ks-pass pass:android --out "$Scratch/run.apk" "$Scratch/aligned.apk"
& $adb -s $Serial install --no-incremental -t --user 0 "$Scratch/run.apk"
try {
    $receipt=& $adb -s $Serial shell am instrument -w "$test/org.pal4.port.ModContentP8Contract"
    $receipt | Tee-Object -FilePath "$Scratch/storage-receipt.txt"
    if (($receipt -join "`n") -notmatch 'PASS p8 immutable=ok shared=ok crossprocess=ok gc=ok') {throw 'P8 storage contract failed'}
} finally { & $adb -s $Serial shell pm uninstall --user 0 $test }
