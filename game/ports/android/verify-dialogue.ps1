[CmdletBinding()]
param(
    [string]$ToolRoot='H:\PAL4\Tools\android',
    [string]$OutputRoot='H:\PAL4\objs\pal4-android',
    [string]$Device='',
    [ValidateRange(1,999)][int]$StartId=1,
    [ValidateRange(1,999)][int]$TalkCount=21,
    [int]$BoundaryService=97,
    [string]$BoundaryError='GOB effect visibility is not bound',
    [switch]$ResumeValidation,
    [switch]$CollectInputOnly,
    [string]$UiPackage='H:\PAL4\Games\PAL4_original_steam\gamedata\ui.cpk',
    [string]$ScenePackage='H:\PAL4\Games\PAL4_original_steam\gamedata\scenedata.cpk',
    [string]$ActorPackage='H:\PAL4\Games\PAL4_original_steam\gamedata\palactor.cpk',
    [string]$ObjectPackage='H:\PAL4\Games\PAL4_original_steam\gamedata\palobject.cpk',
    [string]$SoundDirectory='H:\PAL4\Games\PAL4_original_steam\gamedata\PALSound'
)
$ErrorActionPreference='Stop'
if($BoundaryService -ne 97 -and -not $PSBoundParameters.ContainsKey('BoundaryError')){$BoundaryError=''}
$npcActionBoundary=$BoundaryService -eq 97 -and $BoundaryError -ceq 'GOB effect visibility is not bound'
if($BoundaryService -eq 250 -and -not $BoundaryError){$BoundaryError='placement minimap grid is not bound'}
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$adb=Join-Path $ToolRoot 'platform-tools/adb.exe'
$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
function Adb([string[]]$Arguments){$result=& $adb -s $Device @Arguments;if($LASTEXITCODE -ne 0){throw "ADB失败：$($Arguments[0])"};return $result}
function Read-App([string]$Name){
    # 只读快照可能与原地写入相遇；有限重读，不重发输入/启动等副作用操作。
    for($attempt=0;$attempt -lt 5;$attempt++){
        try{
            $value=(Adb @('shell','run-as','org.pal4.port','cat',"files/$Name")) -join "`n"
            if($Name.EndsWith('.json')){if(-not $value -or $null -eq ($value | ConvertFrom-Json)){throw "JSON快照为空：$Name"}}
            return $value
        }catch{if($attempt -eq 4){throw};Start-Sleep -Milliseconds 150}
    }
}
function Dialog {return (Read-App 'dialog-probe.json') | ConvertFrom-Json}
function Status {return (Read-App 'status.json') | ConvertFrom-Json}
function Send-DialogConfirm {
    Write-Output "发送对白确认键：预期id=$id。"
    Adb @('shell','input','keyevent','KEYCODE_ENTER') | Out-Null
}
function Capture([string]$Name){
    $file=Join-Path $OutputRoot "emulator/dialog-$process-$Name.png"
    for($attempt=0;$attempt -lt 3;$attempt++){
        try{
            Adb @('shell','screencap','-p','/data/local/tmp/pal4-dialog.png')|Out-Null
            Adb @('pull','/data/local/tmp/pal4-dialog.png',$file)|Out-Null
            if((Get-Item $file).Length -eq 0){throw '截图文件为空'}
            return $file
        }catch{if($attempt -eq 2){throw};Start-Sleep -Milliseconds 200}
    }
}
function Wait-Dialog([int]$Id){
    $deadline=[DateTime]::UtcNow.AddSeconds(30)
    do{
        $status=Status
        if($status.game_state -eq 'failed'){throw "对白前脚本失败，服务$($status.game_last_service)"}
        $value=Dialog
        if($value.id -eq $Id -and $value.visible -and $value.configured){return $value}
        Start-Sleep -Milliseconds 100
    }while([DateTime]::UtcNow -lt $deadline)
    throw "未到达原对白$Id"
}
$process=(Adb @('shell','pidof','org.pal4.port') -join '').Trim()
$apkHash=(Get-FileHash (Join-Path $OutputRoot 'app/outputs/apk/debug/app-debug.apk')).Hash
$uiHash=(Get-FileHash $UiPackage).Hash.ToLowerInvariant()
$deviceHash=((Adb @('shell','sha256sum','/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/ui.cpk') -join '').Split(' ')[0]).ToLowerInvariant()
if($uiHash -cne $deviceHash){throw '设备UI包不是用户原文件'}
$legacy=Get-Content (Join-Path $OutputRoot 'emulator/csb-q01-legacy.trace')
$talks=@($legacy | Where-Object {$_ -like 'call 240 *'} | Select-Object -First $TalkCount)
if($talks.Count -ne $TalkCount){throw '缺少原CSB的旧引擎对白记录'}
$snapshots=@();$captures=@();$revealChecks=0;$pageChecks=0;$pause=$null;$j17Hold=$null
$checkpointPath=Join-Path $OutputRoot 'emulator/dialogue-input-checkpoint.json'
if($ResumeValidation){
    $checkpoint=Get-Content $checkpointPath -Raw | ConvertFrom-Json
    if($checkpoint.process -cne $process -or $checkpoint.apk_sha256 -cne $apkHash -or $checkpoint.ui_sha256 -cne $uiHash -or $checkpoint.talk_count -ne $TalkCount){throw '对白检查点不是当前进程/安装包/原UI或目标段落'}
    $snapshots=@($checkpoint.snapshots);$captures=@($checkpoint.captures);$revealChecks=$checkpoint.reveal_checks;$pageChecks=$checkpoint.page_checks;$pause=$checkpoint.pause;$j17Hold=$checkpoint.j17_hold
    $StartId=$TalkCount+1
}elseif($StartId -gt 1){
    $history=@((Read-App 'dialog-frames.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
    for($old=1;$old -lt $StartId;$old++){
        $observed=@($history | Where-Object {$_.id -eq $old -and $_.visible -and $_.configured} | Select-Object -Last 1)
        if(-not $observed.Count){throw '恢复验证缺少前序对白实际记录'}
        $snapshots+=$observed[0]
    }
    if((Dialog).completed -ne $StartId-1){throw '恢复验证的实际完成数不符'}
    if($StartId -gt 8){
        $priorActions=@((Read-App 'player-action-frames.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
        $priorHold=@($priorActions | Where-Object {$_.action.playback.action -ceq 'J17' -and $_.action.playback.paused -and $_.action.playback.hold_events -eq 2} | Select-Object -First 1)
        if(-not $priorHold.Count){throw '恢复验证缺少已发生的J17 HOLD记录'}
        $j17Hold=$priorHold[0].action
    }
}
for($id=$StartId;$id -le $TalkCount;$id++){
    $dialog=Wait-Dialog $id
    if($talks[$id-1] -notmatch ' s:([0-9a-f]+) s:([0-9a-f]*)$'){throw '原对白记录格式不符'}
    $text=[Text.Encoding]::UTF8.GetString([Convert]::FromHexString($Matches[1]))
    $voice=[Text.Encoding]::UTF8.GetString([Convert]::FromHexString($Matches[2]))
    if($dialog.text -cne $text -or $dialog.voice -cne $voice -or -not $dialog.waiting){throw '对白不是原CSB的文本/语音参数或未挂起脚本'}
    if($id -eq 2){
        if($dialog.portrait_name -cne '101G' -or -not $dialog.portrait_left -or $dialog.portrait.member -cne 'imagesets/portrait00.png'){throw '第二句未使用原101G头像'}
    }
    if(-not $pause -and $id -ne 8 -and $dialog.shown -lt $dialog.characters-3){
        Adb @('shell','input','keyevent','KEYCODE_HOME')|Out-Null
        Start-Sleep -Milliseconds 300
        $before=Dialog;$beforeState=Status
        Start-Sleep -Milliseconds 700
        $after=Dialog;$afterState=Status
        if(($before | ConvertTo-Json -Depth 12 -Compress) -cne ($after | ConvertTo-Json -Depth 12 -Compress) -or
            $beforeState.game_calls -ne $afterState.game_calls -or $afterState.game_state -ne 'suspended'){throw '后台对白打字或脚本仍在推进'}
        if($before.shown -lt $before.characters){$pause=@{before=$before;after=$after}}
        Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity')|Out-Null
    }
    if($id -eq 8){
        $holdDeadline=[DateTime]::UtcNow.AddSeconds(10)
        do{
            $holdState=Status
            if($holdState.player_action.playback.action -eq 'J17' -and $holdState.player_action.playback.paused -and $holdState.player_action.playback.hold_events -eq 2){break}
            Start-Sleep -Milliseconds 100
        }while([DateTime]::UtcNow -lt $holdDeadline)
        if($holdState.game_state -ne 'suspended' -or $holdState.game_last_service -ne 240 -or $holdState.player_action.playback.action -ne 'J17' -or
            -not $holdState.player_action.playback.paused -or $holdState.player_action.playback.hold_events -ne 2){throw '非阻塞J17未在对白中达到原HOLD'}
        $j17Hold=$holdState.player_action
    }
    $snapshots+=$dialog
    $pageDeadline=[DateTime]::UtcNow.AddSeconds(30)
    while($true){
        $dialog=Dialog
        if(-not $dialog.visible -or $dialog.id -ne $id){throw "未确认关闭之前对白已经消失：expected=$id actual=$($dialog.id) visible=$($dialog.visible) completed=$($dialog.completed) confirmations=$($dialog.confirmations)"}
        if($dialog.page_end-$dialog.shown -gt 5){
            Send-DialogConfirm;Start-Sleep -Milliseconds 200
            $revealed=Dialog
            if($revealed.id -ne $id -or -not $revealed.visible -or $revealed.page -ne $dialog.page -or $revealed.shown -ne $revealed.page_end){throw '确认键未只补全当前页'}
            $dialog=$revealed;$revealChecks++
        } else {
            # ADB投递有延迟；临近自然打字结束时等待，避免把合法关闭误判成补全失败。
            while($dialog.shown -lt $dialog.page_end){
                Start-Sleep -Milliseconds 100
                $typed=Dialog
                if($typed.id -ne $id -or -not $typed.visible -or $typed.page -ne $dialog.page){throw '未确认时对白或页面自行关闭'}
                if([DateTime]::UtcNow -gt $pageDeadline){throw '等待短句自然显示超时'}
                $dialog=$typed
            }
        }
        Start-Sleep -Milliseconds 150
        if($id -in @(1,2,5,8,14,17,20,21,22,24)){$captures+=Capture "$id-page$($dialog.page)"}
        if($dialog.page+1 -eq $dialog.page_count){Send-DialogConfirm;break}
        $oldPage=$dialog.page;Send-DialogConfirm;Start-Sleep -Milliseconds 200;$dialog=Dialog
        if($dialog.id -ne $id -or -not $dialog.visible -or $dialog.page -ne $oldPage+1){throw '确认键未进入下一页'}
        $pageChecks++
        if([DateTime]::UtcNow -gt $pageDeadline){throw '对白翻页超时'}
    }
}
$checkpoint=@{process=$process;apk_sha256=$apkHash;ui_sha256=$uiHash;talk_count=$TalkCount;snapshots=$snapshots;captures=$captures;reveal_checks=$revealChecks;page_checks=$pageChecks;pause=$pause;j17_hold=$j17Hold}
$checkpoint | ConvertTo-Json -Depth 16 | Set-Content $checkpointPath -Encoding utf8
if($CollectInputOnly){"原对白输入与检查点已采集：$checkpointPath；后续脚本需独立核对。";return}
$deadline=[DateTime]::UtcNow.AddSeconds(15)
do{$final=Status;if($final.game_state -eq 'failed'){break};Start-Sleep -Milliseconds 100}while([DateTime]::UtcNow -lt $deadline)
if($final.game_state -ne 'failed' -or $final.game_last_service -ne $BoundaryService -or $final.game_story -ne 10100){throw "$TalkCount 句对白后未到达原服务 $BoundaryService 边界"}
if($npcActionBoundary){
    $npcRunningCapture=if($final.npc_action.handlers -eq 1){Capture 'npc-J01-running'}else{$null}
    $npcDeadline=[DateTime]::UtcNow.AddSeconds(10)
    do{$final=Status;if($final.npc_action.completed -eq 1 -and $final.npc_action.handlers -eq 0){break};Start-Sleep -Milliseconds 100}while([DateTime]::UtcNow -lt $npcDeadline)
    if($final.npc_action.calls -ne 1 -or $final.npc_action.completed -ne 1 -or $final.npc_action.handlers -ne 0){throw '272原NPC动作未自然完成'}
}

$end=Dialog
if($end.visible -or $end.waiting -or $end.completed -ne $TalkCount -or $end.portrait_name -ne ''){throw '对白关闭后未清头像、完成等待或仍可见'}
$log=Read-App 'runtime.log'
if(($BoundaryError -and -not $log.Contains($BoundaryError)) -or (-not $BoundaryError -and $log -notmatch "unbound game service $BoundaryService") -or @($log.Split("`n") | Where-Object {$_ -like 'dialog completed *'}).Count -ne $TalkCount){throw '实际对白未逐条恢复CSB'}
$actual=@($log.Split("`n") | Where-Object {$_ -like 'game call *'} | ForEach-Object {$_ -replace '^game call ','call '})
$expected=@(Get-Content (Join-Path $OutputRoot 'assets/scripts/NewGame.trace') | Where-Object {$_ -like 'call *'})
$q01=@($legacy | Where-Object {$_ -like 'call *'})
$crossScene=$TalkCount -ge 20 -and $BoundaryService -in @(97,55,76,250,120,258,272)
$callerBoundary=if($crossScene){65}else{$BoundaryService}
$boundary=0;$precedingTalks=0
while($boundary -lt $q01.Count){
    if($q01[$boundary] -like 'call 240 *'){$precedingTalks++}
    if($precedingTalks -ge $(if($crossScene){20}else{$TalkCount}) -and $q01[$boundary] -like "call $callerBoundary *"){break}
    $boundary++
}
if($boundary -ge $q01.Count){throw '原CSB记录中缺少对白后的目标服务边界'}
$expected+=@($q01 | Select-Object -First ($boundary+1))
if($crossScene){
    $outdoorEntry=@(Get-Content (Join-Path $OutputRoot 'emulator/csb-q01-outdoor-legacy.trace') | Where-Object {$_ -like 'call *'})
    if($outdoorEntry.Count -ne 4 -or $outdoorEntry[0] -cne 'call 97 story 10100 s:656e7472616e636530 b:0'){throw '缺少原32位室外入口的独立记录'}
    if($BoundaryService -eq 97 -and -not $npcActionBoundary){$expected+=@($outdoorEntry | Select-Object -First 1)}else{
        if($outdoorEntry[-1] -cne 'call 67 story 10100'){throw '室外入口缺少原67恢复就绪'}
        $expected+=$outdoorEntry
        $tail=$boundary+1
        while($tail -lt $q01.Count){$expected+=$q01[$tail];if($q01[$tail] -like "call $BoundaryService *" -and (-not $npcActionBoundary -or $q01[$tail] -ceq "call 97 story 10100 s:4a656666656374303031 b:1")){break};$tail++}
        if($tail -ge $q01.Count){throw '原调用者缺少室外入口返回后的边界'}
    }
}
if(($actual -join "`n") -cne ($expected -join "`n")){throw '对白流程不符原CSB调用顺序'}
$events=@((Read-App 'dialog-ui-events.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
for($id=1;$id -le $TalkCount;$id++){if(-not @($events | Where-Object {$_.event -eq 'draw' -and $_.id -eq $id -and $_.shown -gt 0}).Count){throw "对白$id未产生实际绘制"}}
$preloaded=@($events | Where-Object {$_.event -eq 'preloaded'} | Select-Object -First 1)
$mediaEvents=@((Read-App 'media-events.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
$firstSound=@($mediaEvents | Where-Object {$_.event -eq 'sound_started' -and $_.id -eq 1} | Select-Object -First 1)
if(-not $preloaded.Count -or -not $firstSound.Count -or $preloaded[0].uptime_ms -ge $firstSound[0].uptime_ms){throw '对白字体/背景未在原音效播放前准备好'}
$members=@($events | Where-Object {$_.event -eq 'image_loaded' -or $_.event -eq 'font_loaded'})
foreach($entry in $members){
    $member=if($entry.event -eq 'font_loaded'){$entry.file -replace '^dialog-cache/',''}else{$entry.member}
    $source=Join-Path $OutputRoot ('prepared-data/ui-'+[IO.Path]::GetFileName($member))
    & (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_package_tests.exe') $UiPackage ($member -replace '/','\') $source | Out-Null
    if($LASTEXITCODE -ne 0 -or (Get-FileHash $source).Hash.ToLowerInvariant() -cne $entry.sha256){throw '实际字体/图片解码输入不符原UI包'}
}
if($revealChecks -eq 0 -or -not $pause -or (Adb @('shell','pidof','org.pal4.port') -join '').Trim() -ne $process){throw '缺少真实补全/暂停或进程改变'}
$actions=(Read-App 'player-action-frames.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json}
if($TalkCount -ge 8){
    $resuming=@($actions | Where-Object {$_.action.playback.action -eq 'J08' -and $_.action.unhold_calls -ge 1 -and $_.action.active_end_handlers -gt 0 -and -not $_.action.playback.paused})
    $firstEnd=@($actions | Where-Object {$_.action.end_calls -eq 1 -and $_.action.completed_end_handlers -eq 1 -and $_.action.end_observed_complete -and $_.action.end_action -eq 'J08'})
    if($resuming.Count -lt 3 -or @($resuming.action.playback.time | Select-Object -Unique).Count -lt 3 -or -not $firstEnd.Count -or -not $j17Hold){throw 'J08未实际解除HOLD/推进/结束或缺少J17非阻塞HOLD'}
}
$j17Pose=$null
if($j17Hold){
    $hostPath=Join-Path $OutputRoot 'prepared-data/J17-device-time-host.json'
    $sampleTime=$j17Hold.playback.time.ToString('R',[Globalization.CultureInfo]::InvariantCulture)
    & (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_actor_playback_tests.exe') $ActorPackage (Join-Path $OutputRoot 'assets/actors/actor_101.p4a') $sampleTime $hostPath J17
    if($LASTEXITCODE -ne 0){throw 'J17同时间主机姿势采样失败'}
    $hostPose=Get-Content $hostPath -Raw | ConvertFrom-Json
    $j17PoseError=[Math]::Abs($hostPose.pose_checksum-$j17Hold.pose_checksum)
    $sourceInSnapshot=-not [string]::IsNullOrEmpty($j17Hold.playback.amf.source_hex)
    if($sourceInSnapshot){$amfMatches=$hostPose.playback.amf.source_hex -ceq $j17Hold.playback.amf.source_hex}
    else{
        # 恢复用逐帧记录省略原字节；仅核对成员、字节数及事件，不冒充原字节快照证明。
        $amfFields=@('member','bytes','events')
        $amfMatches=($hostPose.playback.amf | Select-Object $amfFields | ConvertTo-Json -Depth 8 -Compress) -ceq ($j17Hold.playback.amf | Select-Object $amfFields | ConvertTo-Json -Depth 8 -Compress)
    }
    if($j17PoseError -gt [Math]::Max(.01,[Math]::Abs($hostPose.pose_checksum)*1e-6) -or -not $amfMatches){throw 'J17原AMF或同时间设备姿势不符主机'}
    $j17Pose=@{sample_time=$j17Hold.playback.time;device_checksum=$j17Hold.pose_checksum;host_checksum=$hostPose.pose_checksum;absolute_error=$j17PoseError;source_bytes_in_device_snapshot=$sourceInSnapshot;original_sdk_parity_proven=$false}
}
if($TalkCount -eq 14 -and ($final.player_action.unhold_calls -ne 2 -or $final.player_action.completed_end_handlers -ne 3 -or $final.player_action.active_end_handlers -ne 0)){throw '两次解除HOLD/三次动作结束等待未完成'}
$cameraWait=$null;$extraSound=$null
if($TalkCount -ge 17){
    if($final.player_action.unhold_calls -ne 2 -or $final.player_action.completed_end_handlers -ne $(if($TalkCount -ge 20){6}else{5}) -or $final.player_action.active_end_handlers -ne 0){throw '对白后的解除HOLD/动作结束等待未完成'}
    if($final.camera_track.wait_calls -ne 1 -or $final.camera_track.wait_completed -ne 1 -or $final.camera_track.pending_waits -ne 0){throw '原290镜头等待未实际完成并恢复脚本'}
    $cameraFrames=@((Read-App 'camera-frames.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
    $released=@($cameraFrames | Where-Object {$_.camera.wait_calls -eq 1 -and $_.camera.wait_completed -eq 1 -and $_.camera.pending_waits -eq 0} | Select-Object -First 1)
    if(-not $released.Count){throw '缺少290等待释放的实际镜头更新帧'}
    $cameraWait=$released[0]
    $soundEvents=@($mediaEvents | Where-Object {$_.event -eq 'sound_queued' -and $_.member -eq 'WJ002.wav'})
    $soundSource=Join-Path $SoundDirectory 'WJ002.wav'
    $soundHash=(Get-FileHash $soundSource).Hash.ToLowerInvariant()
    if($soundEvents.Count -ne 1 -or $soundEvents[0].sha256 -cne $soundHash -or $soundEvents[0].bytes -ne (Get-Item $soundSource).Length){throw 'WJ002实际解码输入不符原文件'}
    $soundId=$soundEvents[0].id
    $soundDone=@($mediaEvents | Where-Object {$_.id -eq $soundId -and $_.event -eq 'sound_completed'})
    $soundDeadline=[DateTime]::UtcNow.AddSeconds(10)
    while($soundDone.Count -eq 0 -and [DateTime]::UtcNow -lt $soundDeadline){
        Start-Sleep -Milliseconds 200
        $latestMedia=@((Read-App 'media-events.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
        $soundDone=@($latestMedia | Where-Object {$_.id -eq $soundId -and $_.event -eq 'sound_completed'})
    }
    if($soundDone.Count -ne 1){throw 'WJ002未自然播放完成'}
    $extraSound=@{queued=$soundEvents[0];completed=$soundDone[0];source_sha256=$soundHash}

}
$turnFrames=@()
if($TalkCount -ge 20){
    $turnFrames=@($actions | Where-Object {$_.turn.calls -gt 0})
    $firstMid=@($turnFrames | Where-Object {$_.turn.calls -eq 1 -and $_.turn.active -eq 1 -and $_.turn.yaw -gt 180 -and $_.turn.yaw -lt 297 -and $_.action.playback.action -eq 'C02'})
    $secondMid=@($turnFrames | Where-Object {$_.turn.calls -eq 2 -and $_.turn.active -eq 1 -and $_.turn.yaw -gt 186 -and $_.turn.yaw -lt 297 -and $_.script_state -eq 'suspended'})
    $blends=@($turnFrames | Where-Object {$_.action.playback.blending -and $_.action.playback.blend_weight -gt 0 -and $_.action.playback.blend_weight -lt 1})
    $secondEnd=@($turnFrames | Where-Object {$_.turn.completed -eq 2 -and $_.turn.active -eq 0 -and $_.turn.yaw -eq 186})
    $expectedYaw=if(($npcActionBoundary -or $BoundaryService -eq 272)){252}elseif($BoundaryService -in @(120,258)){318}else{186}
    $expectedTurns=if(($npcActionBoundary -or $BoundaryService -eq 272)){3}else{2}
    $expectedBlockingTurns=if(($npcActionBoundary -or $BoundaryService -eq 272)){2}else{1}
    if($final.player_turn.calls -ne $expectedTurns -or $final.player_turn.completed -ne $expectedTurns -or $final.player_turn.blocking_completed -ne $expectedBlockingTurns -or $final.player_turn.active -ne 0 -or $final.player_turn.yaw -ne $expectedYaw -or -not $secondEnd.Count -or -not $firstMid.Count -or -not $secondMid.Count -or $blends.Count -lt 2){throw '两次转向/同步等待或实际动画混合中间帧缺失'}
}
$outdoor=$null
if($crossScene){
    $outdoor=Read-App 'arena-probe.json' | ConvertFrom-Json
    if($final.gl_error -ne 0 -or $final.triangles -le 6332 -or -not $final.scene_assets_loaded){throw '室外切场后GPU/场景资源状态不符'}
    $sources=Read-App 'arena-source-probe.json' | ConvertFrom-Json
    $outdoorRaw=@($sources.reads | Where-Object {$_.member -like 'arena/Q01/Q01/*' -and $_.source -eq 'scenedata.cpk'})
    $outdoorCache=@($sources.reads | Where-Object {$_.member -like 'arena/Q01/Q01/*' -and $_.source -eq 'user-cache'})
    if($outdoor.world -cne 'Q01' -or $outdoor.scene -cne 'Q01' -or $outdoor.actor_resources -ne 37 -or $outdoor.catalog.npcs.Count -ne 4 -or $outdoor.catalog.gobs.Count -ne 48 -or $outdoor.catalog.events.Count -ne 13 -or $final.scene_initializers -ne 2 -or $final.arena_scene -cne 'Q01' -or -not $outdoorRaw.Count -or $outdoorCache.Count -ne 40){throw '未从原包/用户缓存完成N01到室外Q01装载'}
    $sourceProofPath=Join-Path $OutputRoot 'prepared-data/outdoor-original-source-verification.json'
    $sourceProof=Get-Content $sourceProofPath -Raw | ConvertFrom-Json
    $deployed=Get-Content (Join-Path $OutputRoot 'emulator/arena-cache-Q01-Q01.json') -Raw | ConvertFrom-Json
    if(-not $sourceProof.passed -or $sourceProof.inputs.Count -ne 120 -or $deployed.members.Count -ne 40 -or $deployed.original_records_copied -or $deployed.source_verification_sha256 -cne (Get-FileHash $sourceProofPath).Hash.ToLowerInvariant()){throw '室外缓存缺少120份原包输入证明或部署哈希证明'}
    foreach($entry in $outdoorCache){
        $original=@($deployed.members | Where-Object {$_.member -ceq $entry.member})
        if($original.Count -ne 1 -or $original[0].bytes -ne $entry.bytes){throw '运行时实际缓存成员不符已核对部署清单'}
    }
    $objects=$null;$ready=$null;$objectHash=$null
    if(($npcActionBoundary -or $BoundaryService -in @(55,76,250,120,258,272))){
        $objectHash=(Get-FileHash $ObjectPackage).Hash.ToLowerInvariant()
        $deviceObjectHash=((Adb @('shell','sha256sum','/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/palobject.cpk') -join '').Split(' ')[0]).ToLowerInvariant()
        if($objectHash -cne $deviceObjectHash){throw '设备对象原包不是用户文件'}
        $objects=Read-App 'scene-objects-probe.json' | ConvertFrom-Json
        $ready=Read-App 'arena-ready-probe.json' | ConvertFrom-Json
        $visibilityCalls=if(($npcActionBoundary -or $BoundaryService -in @(76,250,120,258,272))){5}else{3}
        if($objects.objects.Count -ne 48 -or $objects.calls -ne ($visibilityCalls+$(if($npcActionBoundary){1}else{0})) -or $objects.matched -ne $visibilityCalls -or $objects.logs -ne $visibilityCalls -or $final.script_stack_depth -ne 2){throw '室外97未实际完成或未弹出入口'}
        $hiddenNames=if(($npcActionBoundary -or $BoundaryService -in @(76,250,120,258,272))){@('entrance0','entrance1','entrance2','title01')}else{@('entrance0','entrance2')}
        foreach($name in $hiddenNames){
            $item=@($objects.objects | Where-Object {$_.name -ceq $name})
            if($item.Count -ne 1 -or $item[0].visible -ne 0 -or $item[0].world -or $item[0].movement -or $item[0].camera -or $item[0].drawable){throw '隐藏对象仍注册于场景或绘制列表'}
        }
        $entry=@($objects.minimap.icons | Where-Object {$_.name -ceq 'entrance1'})
        if($BoundaryService -eq 55 -and ($objects.minimap.layers -ne 1 -or $objects.minimap.icons.Count -ne 1 -or $entry.Count -ne 1 -or $entry[0].image -cne 'Entry.PNG' -or $entry[0].x -ne 619 -or $entry[0].y -ne 208)){throw '97未刷新真实Q01小地图图标'}
        if(($npcActionBoundary -or $BoundaryService -in @(76,250,120,258,272)) -and ($objects.minimap.layers -ne 1 -or $objects.minimap.icons.Count -ne 0 -or $final.script_immediate_mode -ne $(if(($npcActionBoundary -or $BoundaryService -in @(120,258,272))){0}else{1}) -or $final.script_saved_mode -ne 0 -or $final.script_step_yields -le 0)){throw '55未进入立即模式或两次97未清理地图图标'}
        if(($npcActionBoundary -or $BoundaryService -in @(258,272))){
            if($ready.calls -ne 1 -or -not $ready.completed -or $ready.restore_calls -ne 1 -or $ready.ready -ne 1 -or $ready.restoring -ne 0 -or $ready.input_calls -ne 2 -or $ready.pet_calls -ne 1 -or $ready.grid_calls -ne 1 -or $ready.timestamps[0] -eq 0 -or @($ready.timestamps | Select-Object -Unique).Count -ne 1){throw '120后66未完成真实输入/地图/时钟就绪'}
        }elseif($ready.calls -ne 0 -or $ready.restore_calls -ne 1 -or $ready.ready -ne 0 -or $ready.restoring -ne 0 -or $ready.input_calls -ne 0 -or $ready.pet_calls -ne 0 -or $ready.grid_calls -ne 0 -or ($ready.timestamps -join ',') -cne '0,0,0'){throw '普通新场景67错误执行了就绪副作用'}
        $drawable=@($objects.objects | Where-Object {$_.drawable}).Count
        if($drawable -le 0 -or $final.object_draws -ne $drawable -or $final.object_triangles -le 0){throw '对象登记未被实际GPU绘制消费'}
    }
    $outdoor=@{arena=$outdoor;sources=$sources;objects=$objects;ready=$ready;object_package_sha256=$objectHash;package_records=$outdoorRaw.Count;cached_resources=$outdoorCache.Count;original_sources=$sourceProof;cache_deployment=$deployed}
    if(($npcActionBoundary -or $BoundaryService -in @(250,120,258,272))){
        $npcs=Read-App 'scene-npcs-probe.json' | ConvertFrom-Json
        if($npcs.calls -ne 1 -or $npcs.matched -ne 1 -or $npcs.npcs.Count -ne 4 -or $final.npc_draws -ne 1 -or $final.npc_triangles -le 0){throw '76未显示并实际绘制原NPC'}
        foreach($npc in $npcs.npcs){
            $visible=$npc.name -ceq 'MN001'
            if($npc.active -ne [int]$visible -or $npc.world -ne [int]$visible -or $npc.movement -ne [int]$visible -or $npc.camera -ne [int]$visible -or $npc.drawable -ne [int]$visible -or -not $npc.collision_bound){throw 'NPC场景或碰撞登记不符'}
        }
        $shown=$npcs.npcs[0]
        if($shown.name -cne 'MN001' -or $shown.resource -cne '408' -or $shown.enters -ne 1 -or $shown.leaves -ne 1 -or $shown.animation.action -cne 'Z01' -or $shown.samples -lt 2 -or $shown.animation.frames -le 0 -or $shown.collision_face -le 0){throw '76未执行原Leave/State/Enter及默认动画'}
        $hostPath=Join-Path $OutputRoot 'prepared-data/Q01-device-time-npcs.json'
        $posePath=Join-Path $OutputRoot 'prepared-data/Q01-device-time-npc-pose.txt'
        $sampleTime=$shown.sample_time.ToString('R',[Globalization.CultureInfo]::InvariantCulture)
        & (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_scene_npcs_tests.exe') (Split-Path $ActorPackage -Parent) (Join-Path $OutputRoot 'prepared-data/outdoor-original-runtime') $hostPath $posePath $sampleTime
        if($LASTEXITCODE -ne 0){throw '原NPC同时间主机采样失败'}
        $hostNpc=(Get-Content $hostPath -Raw | ConvertFrom-Json).npcs[0]
        $poseError=[Math]::Abs($hostNpc.pose_checksum-$shown.pose_checksum)
        if($poseError -gt [Math]::Max(.01,[Math]::Abs($shown.pose_checksum)*1e-6) -or ($hostNpc.position -join ',') -cne ($shown.position -join ',') -or ($hostNpc.rotation -join ',') -cne ($shown.rotation -join ',') -or $hostNpc.collision_face -ne $shown.collision_face){throw '原NPC变换/碰撞面或同时间姿势不符主机'}
        $outdoor.npcs=$npcs;$outdoor.npc_pose=@{sample_time=$shown.sample_time;absolute_error=$poseError;original_sdk_parity_proven=$false}
        $placement=Read-App 'player-placement-probe.json' | ConvertFrom-Json
        if($BoundaryService -eq 250){
            if($placement.completed -or $placement.phase -cne 'grid' -or -not $placement.floor_updated -or $placement.grid_updated){throw '250未准确保留旧grid边界'}
        }else{
            if(-not $placement.completed -or $placement.phase -cne 'submitted' -or -not $placement.floor_updated -or -not $placement.grid_updated -or $placement.waits -ne 1 -or ($placement.position -join ',') -cne '-575,61,-576'){throw '250未实际完成有层地图更新和通知'}
            $map=Read-App $(if(($npcActionBoundary -or $BoundaryService -in @(258,272))){'minimap-placement-probe.json'}else{'minimap-player-probe.json'}) | ConvertFrom-Json
            $mapInput=Join-Path $OutputRoot 'emulator/minimap-player-input.json'
            $placementInput=Join-Path $OutputRoot 'emulator/minimap-placement-input.json'
            $map | ConvertTo-Json -Depth 12 | Set-Content $mapInput -Encoding utf8
            $placement | ConvertTo-Json -Depth 8 | Set-Content $placementInput -Encoding utf8
            $reader=Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_package_tests.exe'
            $mapDf=Join-Path $OutputRoot 'prepared-data/player-original-MiniMap.df'
            $mapPng=Join-Path $OutputRoot 'prepared-data/player-original-MiniMap.png'
            $iconPng=Join-Path $OutputRoot 'prepared-data/minimap-player-original.png'
            foreach($entry in @(@($scenePackage,'Q01\Q01\MiniMap.df',$mapDf),@($scenePackage,'Q01\Q01\MiniMap_0.png',$mapPng),@($UiPackage,'minimapIcon\actor.png',$iconPng))){
                & $reader $entry[0] $entry[1] $entry[2] | Out-Null
                if($LASTEXITCODE -ne 0){throw '原地图或玩家图标提取失败'}
            }
            $mapReport=Join-Path $OutputRoot 'emulator/minimap-player-verification.json'
            & python (Join-Path $PSScriptRoot '../tools/verify_minimap_player_report.py') $mapDf $mapPng $iconPng $mapInput $placementInput $mapReport
            if($LASTEXITCODE -ne 0){throw '玩家小地图独立核对失败'}
            $outdoor.minimap_player=@{actual=$map;verification=(Get-Content $mapReport -Raw | ConvertFrom-Json)}
            $placementRotation=Read-App 'player-rotation-probe.json' | ConvertFrom-Json
            if($placementRotation.calls -ne 2 -or $placementRotation.requested -ne 318 -or $placementRotation.rotation[1] -ne 318 -or $final.script_immediate_mode -ne 0){throw '250后253/56未实际完成'}
        }
        $outdoor.placement_boundary=$placement
        if(($npcActionBoundary -or $BoundaryService -eq 272)){
            $walk=Read-App 'player-walk-probe.json' | ConvertFrom-Json
            $walkInput=Join-Path $OutputRoot 'emulator/player-walk-input.json'
            $walkFrames=Join-Path $OutputRoot 'emulator/player-walk-frames.jsonl'
            $walkActions=Join-Path $OutputRoot 'emulator/player-walk-actions.jsonl'
            $walk | ConvertTo-Json -Depth 15 | Set-Content $walkInput -Encoding utf8
            Read-App 'player-walk-frames.jsonl' | Set-Content $walkFrames -Encoding utf8
            Read-App 'player-action-frames.jsonl' | Set-Content $walkActions -Encoding utf8
            $walkResult=Join-Path $OutputRoot 'emulator/player-walk-verification.json'
            & python (Join-Path $PSScriptRoot '../tools/verify_player_walk_report.py') $walkInput $walkFrames (Join-Path $OutputRoot 'prepared-data/Q01-original-walk-motion.json') $walkActions $walkResult
            if($LASTEXITCODE -ne 0){throw '实际行走、速度或原地面路径不符'}
            $walkProof=Get-Content $walkResult -Raw | ConvertFrom-Json
            $walkPosePath=Join-Path $OutputRoot 'prepared-data/C02-device-time-host.json'
            $walkTime=$walkProof.action_sample.playback.time.ToString('R',[Globalization.CultureInfo]::InvariantCulture)
            & (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_actor_playback_tests.exe') $ActorPackage (Join-Path $OutputRoot 'assets/actors/actor_101.p4a') $walkTime $walkPosePath C02
            if($LASTEXITCODE -ne 0){throw 'C02原资源同时间主机采样失败'}
            $hostWalkPose=Get-Content $walkPosePath -Raw | ConvertFrom-Json
            $walkPoseError=[Math]::Abs($hostWalkPose.pose_checksum-$walkProof.action_sample.pose_checksum)
            if($walkPoseError -gt [Math]::Max(.01,[Math]::Abs($hostWalkPose.pose_checksum)*1e-6)){throw '行走C02实际骨架姿势不符主机'}
            if($final.fade_active -or $final.fade_alpha -ne 0 -or $final.player_walk.players[0].rotation[1] -ne 252 -or $final.camera_track.completed -lt 5 -or $final.gl_error -ne 0){throw '行走后转向、淡入、室外镜头或实际GPU不符'}
            $outdoor.walk=@{actual=$walk;verification=$walkProof;pose_error=$walkPoseError;visible_capture=(Capture 'outdoor-walk-completed')}
        }
        if($npcActionBoundary){
            $npcTask=Read-App 'npc-action-probe.json' | ConvertFrom-Json
            $npcInput=Join-Path $OutputRoot 'emulator/npc-action-input.json'
            $npcFrames=Join-Path $OutputRoot 'emulator/npc-action-frames.jsonl'
            $npcResult=Join-Path $OutputRoot 'emulator/npc-action-verification.json'
            $npcTask | ConvertTo-Json -Depth 12 | Set-Content $npcInput -Encoding utf8
            Read-App 'npc-action-frames.jsonl' | Set-Content $npcFrames -Encoding utf8
            & python (Join-Path $PSScriptRoot '../tools/verify_npc_action_report.py') $npcInput $npcFrames $npcResult
            if($LASTEXITCODE -ne 0){throw '272原NPC逐帧动作或完成状态不符'}
            $npcProof=Get-Content $npcResult -Raw | ConvertFrom-Json
            $j01Host=Join-Path $OutputRoot 'prepared-data/Q01-J01-device-time-host.json'
            $j01Vertices=Join-Path $OutputRoot 'prepared-data/Q01-J01-device-time-host-pose.txt'
            $j01Time=$npcProof.sample.sample_time.ToString('R',[Globalization.CultureInfo]::InvariantCulture)
            & (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_scene_npcs_tests.exe') (Split-Path $ActorPackage -Parent) (Join-Path $OutputRoot 'prepared-data/outdoor-original-runtime') $j01Host $j01Vertices $j01Time Q01 J01
            if($LASTEXITCODE -ne 0){throw '原J01同时间主机采样失败'}
            $j01=(Get-Content $j01Host -Raw | ConvertFrom-Json).npcs[0]
            $j01PoseError=[Math]::Abs($j01.pose_checksum-$npcProof.sample.pose_checksum)
            if($j01.animation.duration -ne $npcProof.duration -or $j01PoseError -gt [Math]::Max(.01,[Math]::Abs($j01.pose_checksum)*1e-6)){throw 'J01实际姿势不符原资源同时间主机结果'}
            if($j01.animation.amf.bytes -ne 0 -or $npcProof.sample.animation.amf.bytes -ne 0){throw 'J01原包无AMF但设备读取了其他来源'}
            $failedEffect=@($objects.objects | Where-Object {$_.name -ceq 'Jeffect001'})
            if($failedEffect.Count -ne 1 -or $failedEffect[0].type -ne 8 -or $failedEffect[0].drawable){throw '97未准确停在原类型8特效边界'}
            $outdoor.npc_action=@{actual=$npcTask;verification=$npcProof;pose_error=$j01PoseError;running_capture=$npcRunningCapture;visible_capture=(Capture 'npc-action-completed');effect_boundary=$failedEffect[0]}
        }
        $distanceBefore=$null
        if(($npcActionBoundary -or $BoundaryService -in @(258,272))){
            $distanceBefore=Read-App 'atomic-distance-probe.json' | ConvertFrom-Json
            if(-not $final.gpu_atomic_appearance_contract -or $distanceBefore.engine.enabled -or $distanceBefore.engine.threshold -ne 1200 -or $distanceBefore.engine.scale_option -ne 1 -or $distanceBefore.engine.changes -ne 3 -or $distanceBefore.npcs[0].frames -lt 1 -or $distanceBefore.npcs[0].callbacks -ne 40 -or $distanceBefore.npcs[0].culled -ne 0){throw '120未实际关闭原8450插件或GPU未消费Atomic外观'}
            $player=$distanceBefore.players[0]
            if($player.frames -le 0 -or $player.callbacks -ne 131 -or $player.culled -ne 0){throw '玩家Atomic距离状态未实际消费同姿势骨架'}
            $outdoor.atomic_distance=$distanceBefore
        }
        Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
        Start-Sleep -Milliseconds 400
        $npcPaused=Read-App 'scene-npcs-probe.json' | ConvertFrom-Json
        $pausedState=Status
        Start-Sleep -Milliseconds 700
        $npcStill=Read-App 'scene-npcs-probe.json' | ConvertFrom-Json
        if(($npcPaused | ConvertTo-Json -Depth 12 -Compress) -cne ($npcStill | ConvertTo-Json -Depth 12 -Compress)){throw '后台NPC动画或采样仍在推进'}
        Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
        $resumeDeadline=[DateTime]::UtcNow.AddSeconds(20)
        do{
            Start-Sleep -Milliseconds 200;$resumedState=Status
            $npcResumed=Read-App 'scene-npcs-probe.json' | ConvertFrom-Json
            if($resumedState.context_generation -gt $pausedState.context_generation -and $npcResumed.updates -gt $npcPaused.updates){break}
        }while([DateTime]::UtcNow -lt $resumeDeadline)
        if($resumedState.context_generation -le $pausedState.context_generation -or $npcResumed.updates -le $npcPaused.updates -or $resumedState.game_calls -ne $final.game_calls -or $resumedState.gl_error -ne 0 -or $resumedState.npc_draws -ne 1 -or (Adb @('shell','pidof','org.pal4.port') -join '').Trim() -ne $process){throw 'NPC或EGL未在同进程正常恢复'}
        $fields=@('name','resource','active','position','rotation','world','movement','camera','collision_bound','drawable','enters','leaves','collision_face')
        if((@($npcResumed.npcs | Select-Object $fields) | ConvertTo-Json -Depth 8 -Compress) -cne (@($npcPaused.npcs | Select-Object $fields) | ConvertTo-Json -Depth 8 -Compress)){throw 'EGL恢复改变了NPC状态或重复显隐'}
        $outdoor.npc_lifecycle=@{paused=$npcPaused;resumed=$npcResumed;before_context=$pausedState.context_generation;after_context=$resumedState.context_generation}
        if($distanceBefore){
            $distanceAfter=Read-App 'atomic-distance-probe.json' | ConvertFrom-Json
            foreach($group in @('objects','npcs','players')){
                $beforeDraws=@($distanceBefore.$group | ForEach-Object {$_.draws}) | ConvertTo-Json -Depth 8 -Compress
                $afterDraws=@($distanceAfter.$group | ForEach-Object {$_.draws}) | ConvertTo-Json -Depth 8 -Compress
                if($beforeDraws -cne $afterDraws){throw 'EGL重建改变了关闭8450后的材质或裁剪状态'}
            }
            if($distanceAfter.context_generation -le $distanceBefore.context_generation -or $distanceAfter.engine.changes -ne $distanceBefore.engine.changes -or $distanceAfter.npcs[0].frames -le $distanceBefore.npcs[0].frames){throw 'Atomic CPU所有者未跨EGL保持并继续更新'}
            $outdoor.atomic_distance_lifecycle=@{before=$distanceBefore;after=$distanceAfter}
        }
    }
}
$report=@{outdoor=$outdoor;boundary=@{service=$BoundaryService;expected_error=$BoundaryError;full_chapter_complete=$false};turn_frames=$turnFrames;camera_wait=$cameraWait;extra_sound=$extraSound;j17_pose=$j17Pose;j17_hold=$j17Hold;action_frames=$actions;preloaded_before_sound=$true;resumed_at=$StartId;process=$process;apk_sha256=$apkHash;ui_package_sha256=$uiHash;verified_utc=[DateTime]::UtcNow.ToString('o');dialogs=$snapshots;pause=$pause;reveal_checks=$revealChecks;page_checks=$pageChecks;captures=$captures;ui_inputs=$members;final_dialog=$end;final_state=$final;actual_calls=$actual;chapter_gameplay_validated=$false}
$path=Join-Path $OutputRoot 'emulator/dialogue-verification.json'
$report | ConvertTo-Json -Depth 16 | Set-Content $path -Encoding utf8
"原CSB对白、原头像/字体、动作等待、输入、后台冻结和脚本恢复通过：$path"
