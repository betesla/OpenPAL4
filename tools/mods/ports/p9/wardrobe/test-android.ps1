[CmdletBinding()]
param([Parameter(Mandatory)][string]$Serial,[Parameter(Mandatory)][string]$BuildRoot,
 [Parameter(Mandatory)][string]$Scratch,[Parameter(Mandatory)][string]$Fixture,
 [string]$Roster,[string]$Sdk=$env:ANDROID_HOME,[string]$KeyStore="$env:USERPROFILE/.android/debug.keystore")
$ErrorActionPreference='Stop';$PSNativeCommandUseErrorActionPreference=$true
if($Serial -notmatch '^emulator-[0-9]+$'){throw 'Private emulator required'}
$target='org.pal4.port.vkmods.p9';$test="$target.wardrobecontract";$adb="$Sdk/platform-tools/adb.exe"
if((& $adb -s $Serial shell pm list packages --user 0 $test) -contains "package:$test"){throw 'Test package already exists'}
if(-not ((& $adb -s $Serial shell pm list packages --user 0 $target) -contains "package:$target")){throw 'Install dedicated P9 target first'}
New-Item -ItemType Directory -Path $Scratch,"$Scratch/classes","$Scratch/dex","$Scratch/assets" | Out-Null
Copy-Item "$Fixture/receipt.json" "$Scratch/assets/receipt.json"
Copy-Item "$Fixture/p9.wardrobe_fixture.p4mod" "$Scratch/assets/fixture.p4mod"
if($Roster) {
 foreach($name in @("five","six","badfive")) {
    $dir=New-Item -ItemType Directory -Path "$Scratch/assets/$name"
    foreach($item in @("trust.json","profile.json")){ Copy-Item "$Roster/$name/$item" $dir.FullName }
    if($name -ne "badfive"){ Copy-Item "$Roster/$name/apply.json" $dir.FullName }
    Get-ChildItem "$Roster/$name/library" -Filter 'probe.*.p4mod' | Copy-Item -Destination $dir.FullName
 }
}
$base="$Sdk/platforms/android-35/android.jar";$lib="$BuildRoot/app/intermediates/javac/release/compileReleaseJavaWithJavac/classes";$bt="$Sdk/build-tools/35.0.0"
@"
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$test">
  <uses-sdk android:minSdkVersion="30" android:targetSdkVersion="35" />
  <application android:testOnly="true" android:allowBackup="false" />
  <instrumentation android:name="org.pal4.port.WardrobeContract" android:targetPackage="$target" />
</manifest>
"@ | Set-Content "$Scratch/AndroidManifest.xml" -Encoding utf8NoBOM
& javac -encoding UTF-8 -classpath "$base;$lib" -d "$Scratch/classes" "$PSScriptRoot/WardrobeContract.java"
& jar cf "$Scratch/tests.jar" -C "$Scratch/classes" .
& "$bt/d8.bat" --thread-count 1 --min-api 30 --lib $base --classpath $lib --output "$Scratch/dex" "$Scratch/tests.jar"
& "$bt/aapt2.exe" link -I $base --manifest "$Scratch/AndroidManifest.xml" -o "$Scratch/test.apk"
& jar uf "$Scratch/test.apk" -C "$Scratch/dex" classes.dex -C $Scratch assets
& "$bt/zipalign.exe" -f 4 "$Scratch/test.apk" "$Scratch/aligned.apk"
& "$bt/apksigner.bat" sign --ks $KeyStore --ks-pass pass:android --out "$Scratch/run.apk" "$Scratch/aligned.apk"
& $adb -s $Serial install --no-incremental -t --user 0 "$Scratch/run.apk"
try {
 $receipt=& $adb -s $Serial shell am instrument -w "$test/org.pal4.port.WardrobeContract"
 $receipt | Tee-Object -FilePath "$Scratch/receipt.txt"
 if(($receipt -join "`n") -notmatch 'PASS wardrobe signed disabled grant snapshot revoke'){throw 'Wardrobe contract failed'}
 if($Roster -and ($receipt -join "`n") -notmatch 'five six invalid retained'){throw 'Roster contract failed'}
} finally {& $adb -s $Serial shell pm uninstall --user 0 $test}
