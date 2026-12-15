[CmdletBinding()]
param([string]$Device='emulator-5556',[string]$OutputRoot='H:/PAL4/objs/pal4-android',[string]$ToolRoot='H:/PAL4/Tools/android')
$ErrorActionPreference='Stop';$adb=Join-Path $ToolRoot 'platform-tools/adb.exe'
function Adb([string[]]$Arguments){$r=& $adb -s $Device @Arguments;if($LASTEXITCODE){throw "ADB失败：$($Arguments[0])"};return $r}
function Read-App([string]$Name){
    for($attempt=0;$attempt -lt 5;$attempt++){
        try{
            $value=(Adb @('shell','run-as','org.pal4.port','cat',"files/$Name")) -join "`n"
            if($Name.EndsWith('.json')){if(-not $value -or $null -eq ($value | ConvertFrom-Json)){throw "JSON快照为空：$Name"}}
            return $value
        }catch{if($attempt -eq 4){throw};Start-Sleep -Milliseconds 150}
    }
}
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
$deadline=[DateTime]::UtcNow.AddSeconds(45);$captured=$false
while([DateTime]::UtcNow -lt $deadline){
    $s=(Read-App 'status.json') | ConvertFrom-Json;$d=(Read-App 'dialog-probe.json') | ConvertFrom-Json
    if(-not $captured -and $s.npc_walk.moved_frames -gt 0 -and $s.npc_walk.npcs[0].motion.active){
        Adb @('shell','screencap','-p','/data/local/tmp/pal4-npc-walk.png') | Out-Null
        Adb @('pull','/data/local/tmp/pal4-npc-walk.png',(Join-Path $OutputRoot 'emulator/npc-walk-moving.png')) | Out-Null
        $captured=$true
    }
    if($s.game_state -in @('failed','finished')){break}
    if($d.id -eq 22 -and $d.visible -and $d.configured){
        & (Join-Path $PSScriptRoot 'verify-dialogue.ps1') -Device $Device -OutputRoot $OutputRoot -ToolRoot $ToolRoot -StartId 22 -TalkCount 25 -CollectInputOnly
        break
    }
    Start-Sleep -Milliseconds 120
}
$deadline=[DateTime]::UtcNow.AddSeconds(45)
do{$s=(Read-App 'status.json') | ConvertFrom-Json;if($s.game_state -in @('failed','finished')){break};Start-Sleep -Milliseconds 150}while([DateTime]::UtcNow -lt $deadline)
foreach($file in @('status.json','runtime.log','npc-walk-frames.jsonl','scene-npcs-probe.json','dialog-probe.json','dialog-ui-events.jsonl','dialog-frames.jsonl')){Read-App $file | Set-Content (Join-Path $OutputRoot "emulator/npc-walk-$file") -Encoding utf8}
"实际状态：$($s.game_state)，调用$($s.game_calls)，服务$($s.game_last_service)。采集完成，须独立核对报告。"

'NPC跑动与后续调用已采集，需独立重放核对；并非整章验收。'
