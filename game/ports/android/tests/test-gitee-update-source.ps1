param([Parameter(Mandatory=$true)][string]$AndroidJar)
$ErrorActionPreference = 'Stop'
$java = (Get-Command java).Source
$javac = (Get-Command javac).Source
$scratch = Join-Path ([IO.Path]::GetTempPath()) ('openpal4-gitee-test-' + [Guid]::NewGuid())
New-Item -ItemType Directory -Path $scratch | Out-Null
try {
    $buildConfig = Join-Path $scratch 'BuildConfig.java'
    'package org.pal4.port; class AndroidLauncherActivity {} public final class BuildConfig { public static final int VERSION_CODE = 6; public static final String VERSION_NAME = "test"; public static final String GITEE_RELEASE_REPO = ""; }' |
        Set-Content -Encoding ascii -LiteralPath $buildConfig
    $client = Join-Path $PSScriptRoot '../app/src/main/java/org/pal4/port/AndroidUpdateClient.java'
    $restart = Join-Path $PSScriptRoot '../app/src/main/java/org/pal4/port/AndroidUpdateRestart.java'
    $test = Join-Path $PSScriptRoot 'AndroidUpdateGiteeContract.java'
    & $javac -encoding UTF-8 -cp $AndroidJar -d $scratch $buildConfig $client $restart $test
    if ($LASTEXITCODE) { throw 'Host Java compile failed' }
    & $java -cp ($scratch + [IO.Path]::PathSeparator + $AndroidJar) org.pal4.port.AndroidUpdateGiteeContract
    if ($LASTEXITCODE) { throw 'Gitee URL contract failed' }
} finally {
    $actual = (Resolve-Path -LiteralPath $scratch).Path
    $expectedParent = (Resolve-Path -LiteralPath ([IO.Path]::GetTempPath())).Path
    if ((Split-Path -Parent $actual) -eq $expectedParent -and (Split-Path -Leaf $actual) -match '^openpal4-gitee-test-[a-f0-9-]{36}$') {
        Remove-Item -LiteralPath $actual -Recurse -Force
    }
}
