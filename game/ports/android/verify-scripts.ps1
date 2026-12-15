[CmdletBinding()]
param(
    [string]$ToolRoot='H:\PAL4\Tools\android',
    [string]$OutputRoot='H:\PAL4\objs\pal4-android',
    [string]$Device='',
    [string]$ReportPath=''
)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$adb=Join-Path $ToolRoot 'platform-tools\adb.exe'
if (-not (Test-Path $adb)) { $adb=Join-Path $ToolRoot 'sdk\platform-tools\adb.exe' }
$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
function Adb([string[]]$Arguments) {
    $result=& $adb -s $Device @Arguments
    if ($LASTEXITCODE -ne 0) { throw "ADB failed: $($Arguments[0])" }
    return $result
}
function Read-App([string]$Name) {
    return (Adb @('shell','run-as','org.pal4.port','cat',"files/$Name")) -join "`n"
}
$manifest=Get-Content (Join-Path $OutputRoot 'assets\scripts\chapter\manifest.json') -Raw | ConvertFrom-Json
$apk=Join-Path $OutputRoot 'app\outputs\apk\debug\app-debug.apk'
$localHash=(Get-FileHash $apk -Algorithm SHA256).Hash
$packagePath=((Adb @('shell','pm','path','org.pal4.port') | Select-Object -First 1) -replace '^package:','').Trim()
if (-not $packagePath.EndsWith('/base.apk')) { throw 'Unexpected installed package path' }
$installedHash=((Adb @('shell','sha256sum',$packagePath) -join ' ').Split(' ')[0]).ToUpperInvariant()
if ($localHash -cne $installedHash) { throw 'Installed APK differs from current build; deploy first' }
& (Join-Path $PSScriptRoot 'android-dev.ps1') run -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Device $Device -Scene level_N01 | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'Application launch failed' }
$deadline=[DateTime]::UtcNow.AddSeconds(30)
$status=$null
while ([DateTime]::UtcNow -lt $deadline) {
    $data=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
    if ($LASTEXITCODE -eq 0) {
        try { $status=($data -join "`n") | ConvertFrom-Json } catch { $status=$null }
        if ($status.chapter_script_probe_passed -and $status.fps -gt 0) { break }
    }
    Start-Sleep -Milliseconds 200
}
if (-not $status.chapter_script_probe_passed -or $status.fps -le 0) { throw 'Current process did not produce healthy script status' }
$processBefore=(Adb @('shell','pidof','org.pal4.port') -join '').Trim()
$opening=Read-App 'chapter-script-probe.json' | ConvertFrom-Json
$newGame=Read-App 'script-probe.json' | ConvertFrom-Json
$roles=Read-App 'roles-probe.json' | ConvertFrom-Json
$expectedRoles=Get-Content (Join-Path $OutputRoot 'prepared-data\roles.json') -Raw | ConvertFrom-Json
$roleHash=(Get-FileHash (Join-Path $OutputRoot 'assets\data\roles.p4r') -Algorithm SHA256).Hash
$growthHash=(Get-FileHash (Join-Path $OutputRoot 'assets\data\upgrades.p4u') -Algorithm SHA256).Hash
if ($growthHash -ine $expectedRoles.growth_package_sha256 -or $status.upgrade_records -ne $expectedRoles.growth_record_count) {throw '成长数据来源或记录数不符'}
if ($roleHash -ine $expectedRoles.package_sha256 -or $roles.pointer_bits -ne 64 -or
    $roles.gameplay_initialized -or $roles.roles.Count -ne 4 -or $status.role_records -ne 4) { throw 'Role资源来源或运行时状态不符' }
for ($index=0; $index -lt 4; $index++) {
    $actualRole=$roles.roles[$index]; $expectedRole=$expectedRoles.roles[$index]
    if ($actualRole.player_index -ne $index -or $actualRole.fields.Count -ne 50) {throw 'Role槽位或字段缺失'}
    for ($fieldIndex=0; $fieldIndex -lt 50; $fieldIndex++) {
        $actualField=$actualRole.fields[$fieldIndex]; $expectedField=$expectedRole.fields[$fieldIndex]
        if ($actualField.name -cne $expectedField.name -or $actualField.type -ne $expectedField.type) {throw 'Role字段结构不一致'}
        switch ($expectedField.type) {
            1 {if ($actualField.value -ne $expectedField.value) {throw 'Role整数不一致'}}
            2 {
                $expectedHex=[Convert]::ToHexString([Text.Encoding]::UTF8.GetBytes($expectedField.value)).ToLowerInvariant()
                if ($actualField.text_hex -cne $expectedHex) {throw 'Role文本不一致'}
            }
            3 {if ($actualField.float_bits -ne [Convert]::ToUInt32($expectedField.float_bits,16)) {throw 'Role浮点位不一致'}}
            default {throw '未知Role字段类型'}
        }
    }
}
if ($opening.pointer_bits -ne 64 -or $opening.compiled_modules -ne 4 -or
    $opening.entry -ne $manifest.opening.entry -or $opening.calls -ne $manifest.opening.calls -or
    $opening.initial_story -ne 10100 -or $opening.final_story -ne 10201 -or
    -not $opening.legacy_source_trace_matches -or $opening.game_services_bound -or $opening.chapter_gameplay_validated -or
    (($opening.query_fixture_values -join ',') -ne '0,1')) { throw 'Chapter migration probe failed' }
if (-not $status.chapter_stack_probe_passed -or $opening.stack_calls -ne 169 -or
    $opening.stack_scene_initializers -ne 1 -or -not $opening.stack_real_delay_countdowns -or
    $opening.stack_simulation_seconds -le 0) { throw 'Nested chapter stack/countdown verification failed' }
if ($newGame.calls -ne 8 -or $newGame.service_suspensions -ne 4 -or -not $newGame.original_sdk_trace_matches) {
    throw 'Original NewGame migration probe failed'
}
$traces=@{}
foreach ($pair in @(
    @('chapter-opening-probe.trace','scripts\chapter\Q01-opening.trace'),
    @('newgame-script-probe.trace','scripts\NewGame.trace')
)) {
    $actual=(Read-App $pair[0]).TrimEnd("`r","`n")
    $expected=(Get-Content (Join-Path $OutputRoot "assets\$($pair[1])") -Raw).Replace("`r`n","`n").TrimEnd("`r","`n")
    if ($actual -cne $expected) { throw "Device trace mismatch: $($pair[0])" }
    $traces[$pair[0]]=$actual
}
if ($status.gl_error -ne 0 -or -not $status.gpu_depth_contract -or -not $status.gpu_composition_contract) { throw 'Unhealthy rendering after source probes' }
if ($processBefore -ne (Adb @('shell','pidof','org.pal4.port') -join '').Trim()) { throw 'Process changed during verification' }
$report=@{device=$Device;process=$processBefore;apk_sha256=$localHash;verified_utc=[DateTime]::UtcNow.ToString('o');
    opening=$opening;newgame=$newGame;status=$status;traces=$traces;roles=$roles;
    role_source_sha256=$expectedRoles.source_sha256;role_package_sha256=$roleHash;growth_package_sha256=$growthHash;chapter_gameplay_validated=$false}
if (-not $ReportPath) { $ReportPath=Join-Path $OutputRoot 'emulator\script-verification.json' }
New-Item -ItemType Directory -Force (Split-Path $ReportPath -Parent) | Out-Null
$report | ConvertTo-Json -Depth 10 | Set-Content $ReportPath -Encoding utf8
"64-bit chapter source/script migration verification passed: $ReportPath"
