# Run only against a new private P7 emulator application. Keep the player app intact.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Serial,
    [Parameter(Mandatory)][string]$BuildRoot,
    [Parameter(Mandatory)][string]$Scratch,
    [Parameter(Mandatory)][string]$Fixture,
    [ValidateSet("org.pal4.port.vkmods.p7","org.pal4.port.vkmods.p8")][string]$TargetPackage="org.pal4.port.vkmods.p7",
    [string]$Sdk=$env:ANDROID_HOME,
    [string]$KeyStore="$HOME/.android/debug.keystore"
)
$ErrorActionPreference="Stop"
$PSNativeCommandUseErrorActionPreference=$true
$adb="$Sdk/platform-tools/adb.exe"
if ($Serial -notmatch '^emulator-[0-9]+$') {throw 'Private emulator required'}
$test="$TargetPackage.contract"
if ((& $adb -s $Serial shell pm list packages --user 0 $test) -contains "package:$test") {
    throw 'Existing test package is not owned by this run'
}
$base="$Sdk/platforms/android-35/android.jar"
$lib="$BuildRoot/app/intermediates/javac/release/compileReleaseJavaWithJavac/classes"
$bt="$Sdk/build-tools/35.0.0"
New-Item -ItemType Directory -Path $Scratch,"$Scratch/classes","$Scratch/dex" | Out-Null
@"
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$test">
  <uses-sdk android:minSdkVersion="30" android:targetSdkVersion="35" />
  <application android:testOnly="true" android:allowBackup="false" />
  <instrumentation android:name="org.pal4.port.ModBranchContract" android:targetPackage="$TargetPackage" />
</manifest>
"@ | Set-Content "$Scratch/AndroidManifest.xml" -Encoding utf8NoBOM
& javac -encoding UTF-8 -classpath "$base;$lib" -d "$Scratch/classes" "$PSScriptRoot/../../../../launcher/ports/android/tests/ModBranchContract.java"
& jar cf "$Scratch/tests.jar" -C "$Scratch/classes" .
& "$bt/d8.bat" --thread-count 3 --min-api 30 --lib $base --classpath $lib --output "$Scratch/dex" "$Scratch/tests.jar"
New-Item -ItemType Directory -Path "$Scratch/assets" | Out-Null
Copy-Item "$Fixture/fixture.pem","$Fixture/fixture.json" -Destination "$Scratch/assets/"
& "$bt/aapt2.exe" link -A "$Scratch/assets" -I $base --manifest "$Scratch/AndroidManifest.xml" -o "$Scratch/test.apk"
& jar uf "$Scratch/test.apk" -C "$Scratch/dex" classes.dex
& "$bt/zipalign.exe" -f 4 "$Scratch/test.apk" "$Scratch/aligned.apk"
& "$bt/apksigner.bat" sign --ks $KeyStore --ks-pass pass:android --out "$Scratch/run.apk" "$Scratch/aligned.apk"
& $adb -s $Serial install --no-incremental -t --user 0 "$Scratch/run.apk"
try {
    $receipt=& $adb -s $Serial shell am instrument -w "$test/org.pal4.port.ModBranchContract"
    $receipt | Tee-Object -FilePath "$Scratch/receipt.txt"
    if (($receipt -join "`n") -notmatch 'PASS signed branches=5 previews=2 packages=6 retry=ok space=ok reuse=ok rollback=ok') {
        throw 'Signed trial branches not verified'
    }
} finally {
    & $adb -s $Serial shell pm uninstall --user 0 $test
}
