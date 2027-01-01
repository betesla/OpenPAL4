# Invoke against an installed, idle MOD development APK signed with the same debug key.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Serial,
    [Parameter(Mandatory)][string]$BuildRoot,
    [Parameter(Mandatory)][string]$Proof,
    [Parameter(Mandatory)][string]$PriorPackage,
    [Parameter(Mandatory)][string]$Scratch,
    [string]$P0Fixture,
    [string]$Sdk=$env:ANDROID_HOME,
    [string]$KeyStore="$HOME/.android/debug.keystore",
    [switch]$RequireP2,
    [switch]$RequireP3Base,
    [switch]$RequireEngineSlot
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$adb="$Sdk/platform-tools/adb.exe"
$bt="$Sdk/build-tools/35.0.0"
$base="$Sdk/platforms/android-35/android.jar"
$lib="$BuildRoot/app/intermediates/javac/release/compileReleaseJavaWithJavac/classes"
$source="$PSScriptRoot/../../../launcher/ports/android/tests"
$app='org.pal4.port.vkmods'
$test="$app.contract"
$p2=$false
if ($P0Fixture) {
    $enabled=(Get-Content -LiteralPath "$P0Fixture/active/profile.json" -Encoding UTF8 -Raw | ConvertFrom-Json).enabled
    $extraIds=@('probe.fastjs','probe.fastwasm','probe.decorate')
    $count=@($extraIds | Where-Object { $enabled -ccontains $_ }).Count
    if ($count -ne 0 -and $count -ne $extraIds.Count) { throw 'Incomplete P2 service fixture' }
    $p2=$count -eq $extraIds.Count
}
if ($RequireP2 -and -not $p2) { throw 'Supply the complete P2 directory via -P0Fixture' }
$p3 = Test-Path -LiteralPath "$Proof/official.json"
if ($RequireP3Base -and -not $p3) { throw 'Supply an official P3 proof from stage_official.py' }
if (Test-Path -LiteralPath $Scratch) { throw 'Use a new private scratch directory.' }
if ((& $adb -s $Serial shell pm list packages --user 0 $test) -contains "package:$test") {
    throw "Existing $test is not owned by this run."
}
$classes="$Scratch/classes"
$assets="$Scratch/assets"
New-Item -ItemType Directory -Path $Scratch,$classes,$assets,"$Scratch/dex" | Out-Null
[IO.File]::WriteAllBytes("$assets/bad.p4mod",[byte[]](1,2,3))
Copy-Item -LiteralPath $PriorPackage -Destination "$assets/other.p4mod"
if ($P0Fixture) {
    # Windows aapt serializes nested asset names with backslashes. Add the
    # hierarchy with jar instead so AssetManager can enumerate it on Android.
    $p0 = "$Scratch/extra/assets/p0"
    New-Item -ItemType Directory -Path "$p0/store" | Out-Null
    $fixtureIds=@('probe.first','probe.second','probe.conflict')
    if ($p2) {
        $fixtureIds += $extraIds
        foreach ($name in 'lock.json','profile.json') {
            Copy-Item -LiteralPath "$P0Fixture/ts-only/$name" -Destination "$p0/ts-only-$name"
        }
    }
    foreach ($id in $fixtureIds) {
        Copy-Item -LiteralPath "$P0Fixture/active/library/$id.p4mod" -Destination "$p0/"
    }
    foreach ($name in 'trust.json','lock.json','profile.json') {
        Copy-Item -LiteralPath "$P0Fixture/active/$name" -Destination "$p0/"
    }
    Get-ChildItem -LiteralPath "$P0Fixture/store" -File | Where-Object { $_.Name -cmatch '^[a-f0-9]{64}$' } |
        Copy-Item -Destination "$p0/store/"
}
& python -B "$PSScriptRoot/stream_fixture.py" $assets
if ($LASTEXITCODE) { throw 'Failed to create signed stream contract assets.' }
$cases = @('default','choice-demo.duel','extras','world')
if ($p3 -or (Test-Path -LiteralPath "$Proof/showcase.lock")) { $cases += 'showcase' }
if ($p3) {
    Copy-Item -LiteralPath "$Proof/prior-base.p4mod" -Destination $assets
    if (Test-Path -LiteralPath "$Proof/isolated-signer.txt") {
        Copy-Item -LiteralPath "$Proof/isolated-signer.txt" -Destination $assets
    }
}
foreach ($case in $cases) {
    foreach ($ext in 'profile.json','lock') { Copy-Item -LiteralPath "$Proof/$case.$ext" -Destination $assets }
}
@"
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$test">
  <uses-sdk android:minSdkVersion="30" android:targetSdkVersion="35" />
  <application android:testOnly="true" android:allowBackup="false" />
  <instrumentation android:name="org.pal4.port.ModTrialRunner" android:targetPackage="$app" />
  <instrumentation android:name="org.pal4.port.ModIndexContract" android:targetPackage="$app" />
  <instrumentation android:name="org.pal4.port.ModEngineContract" android:targetPackage="$app" />
</manifest>
"@ | Set-Content "$Scratch/AndroidManifest.xml" -Encoding utf8NoBOM
$files = 'AndroidModsContract','AndroidModFeedContract','AndroidStreamContract','ModTrialRunner','ModIndexContract','ModEngineContract' |
    ForEach-Object { "$source/$_.java" }
& javac -encoding UTF-8 -classpath "$base;$lib" -d $classes @files
& jar cf "$Scratch/tests.jar" -C $classes .
& "$bt/d8.bat" --thread-count 4 --min-api 30 --lib $base --classpath $lib --output "$Scratch/dex" "$Scratch/tests.jar"
& "$bt/aapt2.exe" link -I $base --manifest "$Scratch/AndroidManifest.xml" -A $assets -0 p4mod -0 p4chunk -o "$Scratch/test.apk"
& jar uf "$Scratch/test.apk" -C "$Scratch/dex" classes.dex
if ($P0Fixture) { & jar uf "$Scratch/test.apk" -C "$Scratch/extra" assets }
& "$bt/zipalign.exe" -f 4 "$Scratch/test.apk" "$Scratch/aligned.apk"
& "$bt/apksigner.bat" sign --ks $KeyStore --ks-pass pass:android --out "$Scratch/run.apk" "$Scratch/aligned.apk"
& $adb -s $Serial install --no-incremental -t --user 0 "$Scratch/run.apk"
if ($LASTEXITCODE) { throw 'Test APK install failed' }
try {
    $runners = @('ModIndexContract','ModTrialRunner')
    if ($RequireEngineSlot) { $runners = @('ModEngineContract') + $runners }
    foreach ($runner in $runners) {
        $lines = & $adb -s $Serial shell am instrument --user 0 -w "$test/org.pal4.port.$runner"
        $lines | Tee-Object -FilePath "$Scratch/$runner.log"
        if ($lines -notcontains 'INSTRUMENTATION_CODE: -1') { throw "$runner failed" }
        if ($runner -eq 'ModEngineContract' -and $lines -notcontains 'INSTRUMENTATION_RESULT: real_engine_slot=PASS') {
            throw 'Real companion engine could not verify the active signed configuration'
        }
        if ($runner -eq 'ModTrialRunner' -and $lines -notcontains 'INSTRUMENTATION_RESULT: engine_slots_preflight=PASS') {
            throw 'Android independent engine identity preflight was not exercised'
        }
        if ($runner -eq 'ModTrialRunner' -and $lines -notcontains 'INSTRUMENTATION_RESULT: engine_preflight=PASS') {
            throw 'Android engine package/signature/version preflight was not exercised'
        }
        if ($P0Fixture -and $runner -eq 'ModTrialRunner' -and $lines -notcontains 'INSTRUMENTATION_RESULT: p0=PASS') {
            throw 'Signed cross-platform P0 fixture was not exercised'
        }
        if ($p3 -and $runner -eq 'ModTrialRunner' -and $lines -notcontains 'INSTRUMENTATION_RESULT: p3_base=PASS') {
            throw 'Official base parity and signer-specific revision policy were not exercised'
        }
        if ($p2 -and $runner -eq 'ModTrialRunner' -and $lines -notcontains 'INSTRUMENTATION_RESULT: p2=PASS') {
            throw 'P2 service decisions and PC/Android lock comparison were not exercised'
        }
    }
} finally {
    & $adb -s $Serial uninstall --user 0 $test
}
