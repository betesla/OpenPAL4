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
$inputProcess=$null
function Adb([string[]]$Arguments) {
    $result=& $adb -s $Device @Arguments
    if ($LASTEXITCODE -ne 0) { throw "ADB failed: $($Arguments -join ' ')" }
    return $result
}
function Wait-State([scriptblock]$Condition,[string]$Phase) {
    $deadline=[DateTime]::UtcNow.AddSeconds(25)
    while ([DateTime]::UtcNow -lt $deadline) {
        $data=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
        try { $status=($data -join "`n") | ConvertFrom-Json } catch { $status=$null }
        if ($status -and $status.scene -eq 'level_N01' -and $status.fps -gt 0) {
            if ($status.gl_error -ne 0 -or -not $status.gpu_composition_contract -or -not $status.gpu_depth_contract) {
                throw "Unhealthy movement graphics during $Phase"
            }
            if (& $Condition $status) { $samples.Add(@{ phase=$Phase; status=$status }); return $status }
        }
        Start-Sleep -Milliseconds 200
    }
    throw "No matching movement state during $Phase"
}
function Start-Key([string]$Key,[int]$Duration) {
    return Start-Process $adb -ArgumentList @('-s',$Device,'shell','input','keyevent','--duration',"$Duration",$Key) `
        -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $OutputRoot 'movement-input.stdout.log') `
        -RedirectStandardError (Join-Path $OutputRoot 'movement-input.stderr.log')
}
function Finish-Input {
    if ($script:inputProcess -and -not $script:inputProcess.WaitForExit(15000)) { throw 'Input process did not finish' }
    if ($script:inputProcess -and $script:inputProcess.ExitCode -ne 0) { throw 'Input process failed' }
    $script:inputProcess=$null
}
try {
    & $dev run @options -Scene level_N01 | Out-Null
    $initial=Wait-State { param($s) $s.animation -eq 'C01' -and -not $s.movement_input } 'initial idle'
    $nativeProcess=(Adb @('shell','pidof','org.pal4.port') -join '').Trim()
    $inputProcess=Start-Key KEYCODE_W 8000
    $walking=Wait-State { param($s) $s.movement_input -and $s.animation -eq 'C02' -and $s.movement_distance -gt 5 } 'keyboard walk'
    $wall=Wait-State { param($s) $s.movement_clipped_steps -gt 10 -and $s.movement_obstacle -eq 'wall' } 'wall stop'
    $stable=Wait-State { param($s) $s.movement_clipped_steps -gt $wall.movement_clipped_steps+10 } 'wall remains closed'
    for ($axis=0;$axis -lt 3;$axis++) {
        if ([math]::Abs($stable.instance_position[$axis]-$wall.instance_position[$axis]) -gt .001) { throw 'Wall stop drifted' }
    }
    Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
    Start-Sleep -Milliseconds 500
    Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
    $resumed=Wait-State { param($s) $s.context_generation -gt $stable.context_generation -and
        -not $s.movement_input -and $s.animation -eq 'C01' } 'resume releases held input'
    for ($axis=0;$axis -lt 3;$axis++) {
        if ([math]::Abs($resumed.instance_position[$axis]-$stable.instance_position[$axis]) -gt .001) { throw 'Resume reset actor position' }
    }
    Finish-Input
    $inputProcess=Start-Key KEYCODE_S 1500
    $null=Wait-State { param($s) $s.movement_input -and $s.animation -eq 'C02' -and
        $s.movement_distance -gt $resumed.movement_distance+5 } 'escape wall'
    Finish-Input
    $afterKeyboard=Wait-State { param($s) -not $s.movement_input -and $s.animation -eq 'C01' -and
        $s.movement_distance -gt $resumed.movement_distance+5 } 'keyboard release'

    # Inspect actual Android control bounds instead of assuming display density.
    Adb @('shell','uiautomator','dump','--compressed','/data/local/tmp/pal4-movement-ui.xml') | Out-Null
    [xml]$tree=(Adb @('shell','cat','/data/local/tmp/pal4-movement-ui.xml') -join "`n")
    $right=@($tree.SelectNodes('//node') | Where-Object { $_.GetAttribute('text') -eq [string][char]0x2192 })
    if ($right.Count -ne 1 -or $right[0].GetAttribute('bounds') -notmatch '^\[(\d+),(\d+)\]\[(\d+),(\d+)\]$') {
        throw 'Cannot locate the touch movement control'
    }
    $x=[int](([int]$Matches[1]+[int]$Matches[3])/2); $y=[int](([int]$Matches[2]+[int]$Matches[4])/2)
    $inputProcess=Start-Process $adb -ArgumentList @('-s',$Device,'shell','input','touchscreen','swipe',"$x","$y","$x","$y",'3000') `
        -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $OutputRoot 'movement-input.stdout.log') `
        -RedirectStandardError (Join-Path $OutputRoot 'movement-input.stderr.log')
    $null=Wait-State { param($s) $s.movement_input -and $s.animation -eq 'C02' -and
        $s.movement_accepted_steps -gt $afterKeyboard.movement_accepted_steps } 'touch movement'
    Finish-Input
    $null=Wait-State { param($s) -not $s.movement_input -and $s.animation -eq 'C01' -and
        $s.movement_accepted_steps -gt $afterKeyboard.movement_accepted_steps } 'touch release'
    if ((Adb @('shell','pidof','org.pal4.port') -join '').Trim() -ne $nativeProcess) { throw 'Movement restarted the native process' }
    if (-not $ReportPath) { $ReportPath=Join-Path $OutputRoot 'movement-verification.json' }
    @{ device=$Device; process=$nativeProcess; verified_utc=[DateTime]::UtcNow.ToString('o'); samples=$samples.ToArray();
        full_movement_collision_validated=$false; new_game_spawn_executed=$false; chapter_gameplay_validated=$false } |
        ConvertTo-Json -Depth 7 | Set-Content $ReportPath -Encoding utf8
    "Keyboard/touch/movement/obstacle/lifecycle verification passed: $ReportPath"
} finally {
    if ($inputProcess -and -not $inputProcess.HasExited) { $null=$inputProcess.WaitForExit(15000) }
}
