[CmdletBinding()]
param([string]$Device='emulator-5556',[string]$ToolRoot='H:/PAL4/Tools/android',[string]$OutputRoot='H:/PAL4/objs/pal4-android',[string]$GameData='H:/PAL4/Games/PAL4_original_steam/gamedata')
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$adb=Join-Path $ToolRoot 'platform-tools/adb.exe'
$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
function Adb([string[]]$Arguments){$r=& $adb -s $Device @Arguments;if($LASTEXITCODE){throw "ADB failed: $($Arguments[0])"};return $r}
function Status {$r=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null;if($LASTEXITCODE){return $null};return ($r -join "`n") | ConvertFrom-Json}
function Wait-State([scriptblock]$Predicate){$deadline=[DateTime]::UtcNow.AddSeconds(20);do{$s=Status;if($s){if($s.gl_error -ne 0){throw 'GPU error'};if(& $Predicate $s){return $s}};Start-Sleep -Milliseconds 50}while([DateTime]::UtcNow -lt $deadline);throw "粒子状态超时：$Predicate；$($s | ConvertTo-Json -Depth 8 -Compress)"}
function Action([string]$Name){Adb @('shell','am','start','--activity-single-top','-n','org.pal4.port/.MainActivity','--es','action',$Name) | Out-Null}
function Capture([string]$Name){$remote='/data/local/tmp/pal4-particle.png';$path=Join-Path $OutputRoot "emulator/particle-$Name.png";Adb @('shell','screencap','-p',$remote) | Out-Null;Adb @('pull',$remote,$path) | Out-Null;return $path}
$reports=[Collections.Generic.List[object]]::new()
$hash=(Get-FileHash (Join-Path $OutputRoot 'app/outputs/apk/debug/app-debug.apk')).Hash
$process=''
foreach($label in @('P01','lz')){
    $scene="effect_H077_particle_$label"
    $command=if($process){'scene'}else{'run'}
    & (Join-Path $PSScriptRoot 'android-dev.ps1') $command -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene $scene | Out-Null
    $initial=Wait-State {param($s) $s.scene -ceq $scene -and $s.particle.live -gt 0 -and $s.particle_capture_remaining -gt 0}
    $current=(Adb @('shell','pidof','org.pal4.port') -join '').Trim();if($process -and $process -cne $current){throw '切换粒子模板重启了进程'};$process=$current
    $package=((Adb @('shell','pm','path','org.pal4.port') | Select-Object -First 1) -replace '^package:','').Trim()
    if(((Adb @('shell','sha256sum',$package) -join '').Split(' ')[0]).ToUpperInvariant() -cne $hash){throw '安装包不符'}
    $live=Capture "$label-live"
    Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
    Start-Sleep -Milliseconds 250;$paused=Status
    Start-Sleep -Milliseconds 550;$still=Status
    if(($paused.particle | ConvertTo-Json -Depth 10 -Compress) -cne ($still.particle | ConvertTo-Json -Depth 10 -Compress)){throw '后台粒子仍在模拟'}
    Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
    $resumed=Wait-State {param($s) $s.context_generation -gt $initial.context_generation -and $s.particle_capture_remaining -eq 0}
    if($resumed.particle_created -ne $initial.particle_created -or $resumed.particle_instances -ne 1 -or
       (Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw 'EGL重建了CPU粒子或进程改变'}
    $trace=Join-Path $OutputRoot "emulator/particle-$label-frames.jsonl"
    (Adb @('shell','run-as','org.pal4.port','cat','files/particle-frames.jsonl') -join "`n") | Set-Content $trace -Encoding utf8
    Action stop
    $drained=Wait-State {param($s) $s.particle.live -eq 0}
    $blank=Capture "$label-drained"
    $deltas=Join-Path $OutputRoot "emulator/particle-$label-deltas.txt"
    $hostReport=Join-Path $OutputRoot "emulator/particle-$label-host-replay.json"
    $numeric=Join-Path $OutputRoot "emulator/particle-$label-comparison.json"
    $verifier=Join-Path $PSScriptRoot '../tools/verify_particle_frames.py'
    & python $verifier extract $trace $deltas;if($LASTEXITCODE){throw '粒子时间步提取失败'}
    & (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_effect_particle_tests.exe') (Join-Path $GameData 'Effect.cpk') $hostReport $deltas
    if($LASTEXITCODE){throw '原粒子主机重放失败'}
    $originalLabel=if($label -ceq 'P01'){'P_01'}else{'lz'}
    & python $verifier verify $trace $hostReport $live $blank $numeric $originalLabel;if($LASTEXITCODE){throw '粒子逐帧/像素核对失败'}
    Action emit
    $replayed=Wait-State {param($s) $s.particle.live -gt 0}
    if($replayed.particle_created -ne $initial.particle_created){throw '重开发射重新创建了粒子对象'}
    $reports.Add(@{label=$label;initial=$initial;paused=$paused;resumed=$resumed;drained=$drained;replayed=$replayed;comparison=(Get-Content $numeric -Raw | ConvertFrom-Json)})
}
& (Join-Path $PSScriptRoot 'android-dev.ps1') scene -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene Q01 | Out-Null
$left=Wait-State {param($s) $s.scene -ceq 'Q01' -and $s.particle_instances -eq 0 -and $s.fps -gt 0}
if((Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw '离开粒子预览重启了进程'}
@{apk_sha256=$hash;process=$process;templates=$reports.ToArray();left=$left;chapter_gameplay_validated=$false} | ConvertTo-Json -Depth 16 | Set-Content (Join-Path $OutputRoot 'emulator/particle-verification.json') -Encoding utf8
'两份原H_077粒子、逐帧重放/实际像素、后台冻结/EGL保持、自然耗尽与切场释放通过'
