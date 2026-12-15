[CmdletBinding()]
param([string]$Device='emulator-5556',[string]$ToolRoot='H:/PAL4/Tools/android',[string]$OutputRoot='H:/PAL4/objs/pal4-android',[string]$GameData='H:/PAL4/Games/PAL4_original_steam/gamedata')
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$adb=Join-Path $ToolRoot 'platform-tools/adb.exe';$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
function Adb([string[]]$Arguments){$r=& $adb -s $Device @Arguments;if($LASTEXITCODE){throw "ADB failed: $($Arguments[0])"};return $r}
function Status {$r=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null;if($LASTEXITCODE){return $null};return ($r -join "`n") | ConvertFrom-Json}
function Wait-State([scriptblock]$Predicate){$deadline=[DateTime]::UtcNow.AddSeconds(20);do{$s=Status;if($s){if($s.gl_error -ne 0){throw 'GPU error'};if(& $Predicate $s){return $s}};Start-Sleep -Milliseconds 40}while([DateTime]::UtcNow -lt $deadline);throw "效果状态超时：$Predicate；$($s | ConvertTo-Json -Depth 12 -Compress)"}
function Action([string]$Name){Adb @('shell','am','start','--activity-single-top','-n','org.pal4.port/.MainActivity','--es','action',$Name) | Out-Null}
function Capture([string]$Name){$remote='/data/local/tmp/pal4-sequence.png';$path=Join-Path $OutputRoot "emulator/effect-sequence-$Name.png";Adb @('shell','screencap','-p',$remote) | Out-Null;Adb @('pull',$remote,$path) | Out-Null;return $path}
& (Join-Path $PSScriptRoot 'android-dev.ps1') run -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene effect_H077_sequence | Out-Null
$initial=Wait-State {param($s) $s.scene -ceq 'effect_H077_sequence' -and $s.effect_sequence.scheduler.started -gt 0 -and -not $s.effect_sequence.scheduler.finished}
$process=(Adb @('shell','pidof','org.pal4.port') -join '').Trim();$hash=(Get-FileHash (Join-Path $OutputRoot 'app/outputs/apk/debug/app-debug.apk')).Hash
$package=((Adb @('shell','pm','path','org.pal4.port') | Select-Object -First 1) -replace '^package:','').Trim()
if(((Adb @('shell','sha256sum',$package) -join '').Split(' ')[0]).ToUpperInvariant() -cne $hash){throw '安装包不符'}
$active=Capture active
Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
Start-Sleep -Milliseconds 250;$paused=Status
Start-Sleep -Milliseconds 550;$still=Status
if($paused.effect_sequence.scheduler.finished -or ($paused.effect_sequence | ConvertTo-Json -Depth 14 -Compress) -cne ($still.effect_sequence | ConvertTo-Json -Depth 14 -Compress)){throw '后台完整任务链未暂停或未捕获运行态'}
Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
$final=Wait-State {param($s) $s.effect_sequence.scheduler.finished -and $s.sequence_capture_remaining -eq 0}
if($final.context_generation -le $initial.context_generation -or $final.particle_created -ne 2 -or $final.particle_instances -ne 2 -or $final.effect_preview_created -ne 1 -or $final.effect_preview_instances -ne 1 -or
   (Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw 'EGL重建了实际对象或进程改变'}
$finished=Capture finished
$trace=Join-Path $OutputRoot 'emulator/effect-sequence-frames.jsonl'
(Adb @('shell','run-as','org.pal4.port','cat','files/effect-sequence-frames.jsonl') -join "`n") | Set-Content $trace -Encoding utf8
$deltas=Join-Path $OutputRoot 'emulator/effect-sequence-deltas.txt';$hostReport=Join-Path $OutputRoot 'emulator/effect-sequence-host-replay.json';$numeric=Join-Path $OutputRoot 'emulator/effect-sequence-comparison.json'
$verifier=Join-Path $PSScriptRoot '../tools/verify_effect_sequence.py'
& python $verifier extract $trace $deltas;if($LASTEXITCODE){throw '效果时间步提取失败'}
& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_effect_sequence_tests.exe') (Join-Path $GameData 'Effect.cpk') $hostReport $deltas
if($LASTEXITCODE){throw '原三对象十任务主机重放失败'}
& python $verifier verify $trace $hostReport (Join-Path $OutputRoot 'prepared-data/effect-original-documents/Q01/H_077.json') $active $finished $numeric
if($LASTEXITCODE){throw '三对象/十任务逐帧或实际像素不符'}
Action restart
$restarted=Wait-State {param($s) $s.effect_sequence.runs -eq 2 -and -not $s.effect_sequence.scheduler.finished}
if($restarted.particle_created -ne 2 -or $restarted.effect_preview_created -ne 1){throw '缓存重播重新创建了对象'}
Action stop
$stopped=Wait-State {param($s) $s.effect_sequence.stopped -and $s.effect_sequence.scheduler.finished}
& (Join-Path $PSScriptRoot 'android-dev.ps1') scene -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene Q01 | Out-Null
$left=Wait-State {param($s) $s.scene -ceq 'Q01' -and $s.particle_instances -eq 0 -and $s.effect_preview_instances -eq 0 -and $s.fps -gt 0}
if((Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw '离开完整效果预览重启了进程'}
@{apk_sha256=$hash;process=$process;initial=$initial;paused=$paused;resumed_finished=$final;restarted=$restarted;stopped=$stopped;left=$left;
  comparison=(Get-Content $numeric -Raw | ConvertFrom-Json);chapter_gameplay_validated=$false} | ConvertTo-Json -Depth 18 | Set-Content (Join-Path $OutputRoot 'emulator/effect-sequence-verification.json') -Encoding utf8
'原H_077三对象/十任务、原控制字段/逐帧重放/实际像素、后台/EGL保持、缓存重播和切场释放通过'
