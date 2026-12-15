[CmdletBinding()]
param([string]$Device='emulator-5556',[string]$ToolRoot='H:/PAL4/Tools/android',[string]$OutputRoot='H:/PAL4/objs/pal4-android',[string]$GameData='H:/PAL4/Games/PAL4_original_steam/gamedata')
$ErrorActionPreference='Stop'
$adb=Join-Path $ToolRoot 'platform-tools/adb.exe'
function Adb([string[]]$Arguments){$r=& $adb -s $Device @Arguments;if($LASTEXITCODE){throw "ADB失败：$($Arguments[0])"};return $r}
function Status {$r=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null;if($LASTEXITCODE){return $null};return ($r -join "`n") | ConvertFrom-Json}
function Wait-State([scriptblock]$Predicate){$deadline=[DateTime]::UtcNow.AddSeconds(25);do{$s=Status;if($s){if($s.error){throw $s.error};if($s.gl_error -ne 0){throw 'GPU错误'};if(& $Predicate $s){return $s}};Start-Sleep -Milliseconds 40}while([DateTime]::UtcNow -lt $deadline);throw "特效生命周期超时：$Predicate；$($s | ConvertTo-Json -Depth 15 -Compress)"}
function Action([string]$Name){Adb @('shell','am','start','--activity-single-top','-n','org.pal4.port/.MainActivity','--es','action',$Name) | Out-Null}
function Capture([string]$Name){$remote='/data/local/tmp/pal4-playback.png';$path=Join-Path $OutputRoot "emulator/effect-playback-$Name.png";Adb @('shell','screencap','-p',$remote) | Out-Null;Adb @('pull',$remote,$path) | Out-Null;return $path}
& (Join-Path $PSScriptRoot 'android-dev.ps1') run -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene effect_H077_playback | Out-Null
$initial=Wait-State {param($s) $s.scene -ceq 'effect_H077_playback' -and $s.effect_playback.active -eq 1 -and $s.effect_playback.dialogs[0].sequence.scheduler.started -gt 0}
$process=(Adb @('shell','pidof','org.pal4.port') -join '').Trim();$hash=(Get-FileHash (Join-Path $OutputRoot 'app/outputs/apk/debug/app-debug.apk')).Hash
$package=((Adb @('shell','pm','path','org.pal4.port') | Select-Object -First 1) -replace '^package:','').Trim()
if(((Adb @('shell','sha256sum',$package) -join '').Split(' ')[0]).ToUpperInvariant() -cne $hash){throw '安装包不符'}
$active=Capture active
Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
Start-Sleep -Milliseconds 250;$paused=Status;Start-Sleep -Milliseconds 550;$still=Status
if($paused.effect_playback.active -ne 1 -or ($paused.effect_playback | ConvertTo-Json -Depth 18 -Compress) -cne ($still.effect_playback | ConvertTo-Json -Depth 18 -Compress)){throw '后台生命周期未冻结'}
Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
$natural=Wait-State {param($s) $s.effect_playback.active -eq 0 -and $s.effect_playback.cached -eq 1}
if($natural.context_generation -le $initial.context_generation -or $natural.particle_created -ne 2 -or $natural.effect_preview_created -ne 1){throw 'EGL重建了对象或没有恢复'}
$finished=Capture finished
Action restart
$restarted=Wait-State {param($s) $s.effect_playback.created -eq 2 -and $s.effect_playback.dialogs[0].sequence.objects[1].state.live -gt 0}
if($restarted.particle_created -ne 2 -or $restarted.effect_preview_created -ne 1){throw '缓存重播创建了对象'}
Action stop
$pending=Wait-State {param($s) $s.effect_playback.active -eq 0 -and $s.effect_playback.pending -eq 1}
Action restart
$overlap=Wait-State {param($s) $s.effect_playback.active -eq 1 -and $s.effect_playback.pending -eq 1 -and $s.effect_playback.created -eq 3}
Action stop
$two=Wait-State {param($s) $s.effect_playback.pending -eq 2}
$drained=Wait-State {param($s) $s.effect_playback.pending -eq 0 -and $s.effect_playback.cached -eq 2}
Action restart
$last=Wait-State {param($s) $s.effect_playback.created -eq 4 -and $s.effect_playback.active -eq 1}
$final=Wait-State {param($s) $s.effect_playback.active -eq 0 -and $s.effect_playback.pending -eq 0 -and $s.effect_playback.cached -eq 2}
if($final.particle_created -ne 4 -or $final.effect_preview_created -ne 2){throw '重叠/缓存实例数不符'}
$trace=Join-Path $OutputRoot 'emulator/effect-playback-frames.jsonl'
(Adb @('shell','run-as','org.pal4.port','cat','files/effect-playback-frames.jsonl') -join "`n") | Set-Content $trace -Encoding utf8
$steps=Join-Path $OutputRoot 'emulator/effect-playback-steps.txt';$hostReport=Join-Path $OutputRoot 'emulator/effect-playback-host-replay.json';$numeric=Join-Path $OutputRoot 'emulator/effect-playback-comparison.json';$verifier=Join-Path $PSScriptRoot '../tools/verify_effect_playback.py'
& python $verifier extract $trace $steps;if($LASTEXITCODE){throw '生命周期命令/时间步提取失败'}
& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_effect_playback_tests.exe') (Join-Path $GameData 'Effect.cpk') $hostReport $steps;if($LASTEXITCODE){throw '原包生命周期主机重放失败'}
& python $verifier verify $trace $hostReport $active $finished $numeric;if($LASTEXITCODE){throw '设备生命周期/实际像素不符'}
& (Join-Path $PSScriptRoot 'android-dev.ps1') scene -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene Q01 | Out-Null
$left=Wait-State {param($s) $s.scene -ceq 'Q01' -and $s.particle_instances -eq 0 -and $s.effect_preview_instances -eq 0 -and $s.fps -gt 0}
if((Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw '切场改变进程'}
@{apk_sha256=$hash;process=$process;initial=$initial;paused=$paused;natural=$natural;restarted=$restarted;pending=$pending;overlap=$overlap;two_pending=$two;drained=$drained;final=$final;left=$left;comparison=(Get-Content $numeric -Raw | ConvertFrom-Json);chapter_gameplay_validated=$false} | ConvertTo-Json -Depth 21 | Set-Content (Join-Path $OutputRoot 'emulator/effect-playback-verification.json') -Encoding utf8
'原GOB显隐、句柄active/pending、自然回收、重叠耗尽、缓存、EGL与切场释放通过'
