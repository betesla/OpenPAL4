[CmdletBinding()]
param([Parameter(Mandatory)][string]$BuildRoot,[Parameter(Mandatory)][string]$Scratch,
 [switch]$Recording,[string]$Sdk=$env:ANDROID_HOME,[string]$KeyStore="$env:USERPROFILE/.android/debug.keystore")
$ErrorActionPreference='Stop';$PSNativeCommandUseErrorActionPreference=$true
$target='org.pal4.port.vkmods.library';$entry=if ($Recording) {'RecordingProof'} else {'ReplaySetup'}
$test="$target.$($entry.ToLowerInvariant())"
New-Item -ItemType Directory -Path $Scratch,"$Scratch/classes","$Scratch/dex" | Out-Null
$base="$Sdk/platforms/android-35/android.jar";$lib="$BuildRoot/app/intermediates/javac/release/compileReleaseJavaWithJavac/classes";$bt="$Sdk/build-tools/35.0.0"
@"
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$test">
 <uses-sdk android:minSdkVersion="30" android:targetSdkVersion="35" />
 <application android:testOnly="true" android:allowBackup="false" />
 <instrumentation android:name="org.pal4.port.$entry" android:targetPackage="$target" />
</manifest>
"@ | Set-Content "$Scratch/AndroidManifest.xml" -Encoding utf8NoBOM
& javac -J-XX:ActiveProcessorCount=1 -encoding UTF-8 -classpath "$base;$lib" -d "$Scratch/classes" "$PSScriptRoot/$entry.java"
& jar cf "$Scratch/tests.jar" -C "$Scratch/classes" .
& "$bt/d8.bat" --thread-count 1 --min-api 30 --lib $base --classpath $lib --output "$Scratch/dex" "$Scratch/tests.jar"
& "$bt/aapt2.exe" link -I $base --manifest "$Scratch/AndroidManifest.xml" -o "$Scratch/test.apk"
& jar uf "$Scratch/test.apk" -C "$Scratch/dex" classes.dex
& "$bt/zipalign.exe" -f 4 "$Scratch/test.apk" "$Scratch/aligned.apk"
& "$bt/apksigner.bat" sign --ks $KeyStore --ks-pass pass:android --out "$Scratch/run.apk" "$Scratch/aligned.apk"
Write-Output "$Scratch/run.apk"
