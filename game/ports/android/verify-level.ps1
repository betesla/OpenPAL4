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
$dev=Join-Path $PSScriptRoot 'android-dev.ps1'
$options=@{ ToolRoot=$ToolRoot; OutputRoot=$OutputRoot; Device=$Device }
$samples=[Collections.Generic.List[object]]::new()
function Wait-Level([string]$Name,[int]$Context=1,[double]$After=-1) {
    $deadline=[DateTime]::UtcNow.AddSeconds(30)
    while ([DateTime]::UtcNow -lt $deadline) {
        $data=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
        try { $status=($data -join "`n") | ConvertFrom-Json } catch { $status=$null }
        if ($status -and $status.scene -eq $Name -and $status.context_generation -ge $Context -and $status.fps -gt 0) {
            if ($status.gl_error -ne 0 -or -not $status.gpu_composition_contract) { throw 'GPU composition contract failed' }
            if ($Name -eq 'level_N01') {
                if (-not $status.composed_scene -or $status.actor_frames -ne 134 -or
                    $status.floor_triangles -ne 105 -or $status.wall_triangles -ne 102 -or
                    [math]::Abs($status.floor_y-7.27765) -gt .001 -or $status.floor_source_triangle -ne 39 -or
                    $status.level_world -ne 'N01' -or $status.level_actor -ne 'actor_101' -or
                    [math]::Abs($status.instance_position[0]+158) -gt .001 -or
                    [math]::Abs($status.instance_position[1]-7.3) -gt .001 -or
                    [math]::Abs($status.instance_position[2]-40) -gt .001 -or $status.instance_yaw -ne 180) {
                    throw 'Unexpected level resources, source floor hit or instance transform'
                }
                if ($status.animation_seconds -le $After) { Start-Sleep -Milliseconds 250; continue }
            }
            $samples.Add($status); return $status
        }
        Start-Sleep -Milliseconds 250
    }
    throw "No healthy $Name status within 30 seconds"
}
& $dev run @options -Scene level_N01 | Out-Null
$first=Wait-Level level_N01
$processId=(& $adb -s $Device shell pidof org.pal4.port).Trim()
$second=Wait-Level level_N01 -After ($first.animation_seconds+.5)
if ([math]::Abs($first.pose_checksum-$second.pose_checksum) -lt .0001) { throw 'Composed actor pose did not animate' }
& $adb -s $Device shell input keyevent KEYCODE_HOME | Out-Null
Start-Sleep -Seconds 1
& $adb -s $Device shell am start -W --activity-single-top -n org.pal4.port/.MainActivity | Out-Null
$null=Wait-Level level_N01 ($second.context_generation+1)
foreach ($name in @('N01','actor_103','level_N01')) {
    & $dev scene @options -Scene $name | Out-Null
    $null=Wait-Level $name
    if ((& $adb -s $Device shell pidof org.pal4.port).Trim() -ne $processId) { throw 'Level/resource switching restarted native process' }
}
if (-not $ReportPath) { $ReportPath=Join-Path $OutputRoot 'level-verification.json' }
@{ device=$Device; process=$processId; verified_utc=[DateTime]::UtcNow.ToString('o');
    samples=$samples.ToArray(); new_game_spawn_executed=$false; full_movement_collision_validated=$false;
    chapter_gameplay_validated=$false } | ConvertTo-Json -Depth 6 | Set-Content $ReportPath -Encoding utf8
"Composed world/actor/floor/lifecycle verification passed: $ReportPath"
