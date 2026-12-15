[CmdletBinding()]
param([string]$Device='emulator-5556',[string]$OutputRoot='H:/PAL4/objs/pal4-android',[string]$ToolRoot='H:/PAL4/Tools/android')
$ErrorActionPreference='Stop';$adb=Join-Path $ToolRoot 'platform-tools/adb.exe'
function Adb([string[]]$Arguments){$r=& $adb -s $Device @Arguments;if($LASTEXITCODE){throw "ADB失败：$($Arguments[0])"};return $r}
function Read-App([string]$Name){(Adb @('shell','run-as','org.pal4.port','cat',"files/$Name")) -join "`n"}
Adb @('shell','am','force-stop','org.pal4.port') | Out-Null
Adb @('shell','run-as','org.pal4.port','rm','-f','files/status.json','files/dialog-probe.json') | Out-Null
& (Join-Path $PSScriptRoot 'android-dev.ps1') run -Device $Device -Scene level_N01 -Animation new_game -OutputRoot $OutputRoot -ToolRoot $ToolRoot | Out-Null
$deadline=[DateTime]::UtcNow.AddSeconds(330);$ready=$false
while([DateTime]::UtcNow -lt $deadline){
    try{$s=(Read-App 'status.json') | ConvertFrom-Json;$d=(Read-App 'dialog-probe.json') | ConvertFrom-Json}catch{Start-Sleep -Milliseconds 250;continue}
    if($s.game_state -eq 'failed'){throw "首句前失败：$($s.game_last_service)"}
    if($d.id -eq 1 -and $d.visible -and $d.configured){$ready=$true;break}
    Start-Sleep -Milliseconds 200
}
if(-not $ready){throw '未到首句对白'}
& (Join-Path $PSScriptRoot 'verify-dialogue.ps1') -Device $Device -OutputRoot $OutputRoot -ToolRoot $ToolRoot -CollectInputOnly
$deadline=[DateTime]::UtcNow.AddSeconds(45)
do{$s=(Read-App 'status.json') | ConvertFrom-Json;if($s.game_state -in @('failed','finished')){break};Start-Sleep -Milliseconds 150}while([DateTime]::UtcNow -lt $deadline)
foreach($file in @('status.json','runtime.log','npc-action-frames.jsonl','scene-npcs-probe.json')){Read-App $file | Set-Content (Join-Path $OutputRoot "emulator/npc-end-$file") -Encoding utf8}
"实际状态：$($s.game_state)，调用$($s.game_calls)，服务$($s.game_last_service)。采集完成，须独立核对报告。"

& python (Join-Path $PSScriptRoot '../tools/verify_npc_end.py') $OutputRoot
if($LASTEXITCODE){throw 'NPC结束等待独立核对失败'}
