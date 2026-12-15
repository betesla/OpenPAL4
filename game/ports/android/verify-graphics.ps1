[CmdletBinding()]
param(
    [string]$ToolRoot='H:\PAL4\Tools\android',
    [string]$OutputRoot='H:\PAL4\objs\pal4-android',
    [string]$Device='',
    [string]$ReportPath=''
)
$ErrorActionPreference='Stop'
$adb=Join-Path $ToolRoot 'platform-tools\adb.exe'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
$dev=Join-Path $PSScriptRoot 'android-dev.ps1'
$options=@{ ToolRoot=$ToolRoot; OutputRoot=$OutputRoot; Device=$Device }
$samples=[Collections.Generic.List[object]]::new()
function Wait-Scene([string]$Name,[int]$MinimumContext=1) {
    $deadline=[DateTime]::UtcNow.AddSeconds(20)
    while ([DateTime]::UtcNow -lt $deadline) {
        $data=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
        if ($LASTEXITCODE -eq 0 -and $data) {
            try { $status=($data -join "`n") | ConvertFrom-Json } catch { $status=$null }
            if ($status -and $status.scene -eq $Name -and $status.width -gt 0 -and
                $status.fps -gt 0 -and $status.gpu_depth_contract -and $status.gpu_effect_geometry_contract -and $status.context_generation -ge $MinimumContext) {
                if ($status.gl_error -ne 0) { throw "GL error in $Name" }
                $samples.Add($status); return
            }
        }
        Start-Sleep -Milliseconds 500
    }
    throw "No healthy $Name status within 20 seconds"
}
& $dev run @options -Scene Q01 | Out-Null
Wait-Scene Q01
$initial=(& $adb -s $Device shell pidof org.pal4.port).Trim()
foreach ($name in @('N01','N02','N02Y','N03','N03Y','Q01Y','Q01')) {
    & $dev scene @options -Scene $name | Out-Null
    Wait-Scene $name
    $current=(& $adb -s $Device shell pidof org.pal4.port).Trim()
    if ($current -ne $initial) { throw 'Scene switch restarted or crashed the native process' }
}
$generation=$samples[$samples.Count-1].context_generation
& $adb -s $Device shell input keyevent KEYCODE_HOME | Out-Null
Start-Sleep -Seconds 1
& $adb -s $Device shell am start -W --activity-single-top -n org.pal4.port/.MainActivity | Out-Null
Wait-Scene Q01 ($generation+1)
$current=(& $adb -s $Device shell pidof org.pal4.port).Trim()
if ($current -ne $initial) { throw 'Pause/resume restarted or crashed the native process' }
$trace=& $dev logs @options
$contracts=@($trace | Select-String 'GPU world depth contract passed')
if ($contracts.Count -lt 2) { throw 'Resume did not recreate and revalidate the GLES context' }
$abi=(& $adb -s $Device shell getprop ro.product.cpu.abi).Trim()
if ($LASTEXITCODE -ne 0) { throw 'Could not read device ABI.' }
$emulated=(& $adb -s $Device shell getprop ro.kernel.qemu).Trim() -eq '1'
$report=@{ device=$Device; abi=$abi; emulator=$emulated; verified_utc=[DateTime]::UtcNow.ToString('o');
    process=$initial; scenes=$samples.ToArray();
    gpu_context_contracts=$contracts.Count; scene_switch_process_preserved=$true;
    pause_resume_process_preserved=$true; chapter_gameplay_validated=$false }
if (-not $ReportPath) { $ReportPath=Join-Path $OutputRoot 'graphics-verification.json' }
$report | ConvertTo-Json -Depth 6 | Set-Content $ReportPath -Encoding utf8
"Graphics device verification passed: $ReportPath"
