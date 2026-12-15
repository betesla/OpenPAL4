[CmdletBinding()]
param([string]$Device='emulator-5556',[string]$ToolRoot='H:/PAL4/Tools/android',[string]$OutputRoot='H:/PAL4/objs/pal4-android',[string]$GameData='H:/PAL4/Games/PAL4_original_steam/gamedata',[switch]$UseRunning)
$ErrorActionPreference='Stop';$env:PYTHONUTF8='1';$adb=Join-Path $ToolRoot 'platform-tools/adb.exe'
function Adb([string[]]$Arguments){$r=& $adb -s $Device @Arguments;if($LASTEXITCODE){throw "ADB失败：$($Arguments[0])"};return $r}
function Read-App([string]$Name){return (Adb @('shell','run-as','org.pal4.port','cat',"files/$Name")) -join "`n"}
function Status {try{return (Read-App 'status.json') | ConvertFrom-Json}catch{return $null}}
function Capture([string]$Name){$remote='/data/local/tmp/pal4-scene-effect.png';$path=Join-Path $OutputRoot "emulator/scene-effect-$Name.png";Adb @('shell','screencap','-p',$remote) | Out-Null;Adb @('pull',$remote,$path) | Out-Null;return $path}
$sourceHash=(Get-FileHash (Join-Path $GameData 'Effect.cpk')).Hash
$deviceHash=((Adb @('shell','sha256sum','/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/effect.cpk') -join '').Split(' ')[0]).ToUpperInvariant()
if($sourceHash -cne $deviceHash){throw '设备Effect.cpk不符用户原包'}
if(-not $UseRunning){& (Join-Path $PSScriptRoot 'android-dev.ps1') run -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene level_N01 -Animation new_game | Out-Null}
$deadline=[DateTime]::UtcNow.AddSeconds(330)
do{$s=Status;if($s -and $s.game_state -eq 'failed'){throw "首句前失败：$($s.game_last_service)"};try{$d=(Read-App 'dialog-probe.json') | ConvertFrom-Json}catch{$d=$null};if($d.visible -and $d.id -eq 1 -and $d.configured){break};Start-Sleep -Milliseconds 150}while([DateTime]::UtcNow -lt $deadline)
if(-not $d.visible -or $d.id -ne 1){throw '未显示新游戏首句对白'}
& (Join-Path $PSScriptRoot 'verify-dialogue.ps1') -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -CollectInputOnly
if($LASTEXITCODE){throw '原对白输入采集失败'}
$process=(Adb @('shell','pidof','org.pal4.port') -join '').Trim();$hash=(Get-FileHash (Join-Path $OutputRoot 'app/outputs/apk/debug/app-debug.apk')).Hash
$deadline=[DateTime]::UtcNow.AddSeconds(40);$captures=@();$seen=@{}
do{$s=Status;if($s.effect_playback.active -and $s.effect_preview_triangles -gt 0 -and -not $seen.ContainsKey([int]$s.effect_playback.created)){$seen[[int]$s.effect_playback.created]=$true;$captures+=Capture "active-$($s.effect_playback.created)"};if($s.game_state -eq 'failed'){break};Start-Sleep -Milliseconds 100}while([DateTime]::UtcNow -lt $deadline)
if($s.game_state -ne 'failed' -or $s.game_last_service -ne 273){throw "未到达后续273边界：$($s.game_state) / $($s.game_last_service)"}
$deadline=[DateTime]::UtcNow.AddSeconds(8)
do{$s=Status;if($s.effect_playback.active -eq 0 -and $s.effect_playback.cached -eq 1 -and $s.npc_action.handlers -eq 0){break};Start-Sleep -Milliseconds 100}while([DateTime]::UtcNow -lt $deadline)
$finalPath=Join-Path $OutputRoot 'emulator/scene-effect-final.json';$s | ConvertTo-Json -Depth 24 | Set-Content $finalPath -Encoding utf8
$paths=@{};foreach($name in @('runtime.log','scene-effect-frames.jsonl','scene-objects-probe.json')){$path=Join-Path $OutputRoot "emulator/scene-effect-$name";(Read-App $name) | Set-Content $path -Encoding utf8;$paths[$name]=$path}
$comparison=Join-Path $OutputRoot 'emulator/scene-effect-comparison.json'
& python (Join-Path $PSScriptRoot '../tools/verify_scene_effects.py') $paths['runtime.log'] (Join-Path $OutputRoot 'assets/scripts/NewGame.trace') (Join-Path $OutputRoot 'emulator/csb-q01-legacy.trace') (Join-Path $OutputRoot 'emulator/csb-q01-outdoor-legacy.trace') $paths['scene-effect-frames.jsonl'] $finalPath $paths['scene-objects-probe.json'] (Join-Path $OutputRoot 'emulator/dialogue-input-checkpoint.json') $comparison
if($LASTEXITCODE){throw '真实CSB场景特效核对失败'}
$captures+=Capture completed
& (Join-Path $PSScriptRoot 'android-dev.ps1') scene -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene Q01 | Out-Null
$deadline=[DateTime]::UtcNow.AddSeconds(15)
do{$left=Status;if($left.scene -ceq 'Q01' -and $left.particle_instances -eq 0 -and $left.effect_preview_instances -eq 0){break};Start-Sleep -Milliseconds 100}while([DateTime]::UtcNow -lt $deadline)
if($left.scene -cne 'Q01' -or $left.particle_instances -ne 0 -or $left.effect_preview_instances -ne 0 -or (Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw '实际场景特效退出未释放或进程改变'}
@{process=$process;apk_sha256=$hash;effect_cpk_sha256=$sourceHash;captures=$captures;final=$s;left=$left;comparison=(Get-Content $comparison -Raw | ConvertFrom-Json);chapter_gameplay_validated=$false} | ConvertTo-Json -Depth 25 | Set-Content (Join-Path $OutputRoot 'emulator/scene-effect-verification.json') -Encoding utf8
'真实原CSB两次Jeffect001、原调用顺序、实际GPU/缓存/自然完成和切场释放通过；下一边界273。'
