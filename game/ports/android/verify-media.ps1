[CmdletBinding()]
param(
    [string]$ToolRoot='H:\PAL4\Tools\android',
    [string]$OutputRoot='H:\PAL4\objs\pal4-android',
    [string]$Device='',
    [string]$ReportPath='',
    [string]$ScriptPackage='H:\PAL4\Games\PAL4_original_steam\gamedata\script.cpk',
    [string]$MusicPackage='H:\PAL4\Games\PAL4_original_steam\gamedata\Music\p23.smp',
    [string]$ScenePackage='H:\PAL4\Games\PAL4_original_steam\gamedata\scenedata.cpk',
    [string]$WorldPackage='H:\PAL4\Games\PAL4_original_steam\gamedata\PALWorld\q01.cpk',
    [string]$ActorPackage='H:\PAL4\Games\PAL4_original_steam\gamedata\palactor.cpk',
    [string]$ObjectPackage='H:\PAL4\Games\PAL4_original_steam\gamedata\palobject.cpk',
    [string]$SoundFile='H:\PAL4\Games\PAL4_original_steam\gamedata\PALSound\WJ001.wav',
    [string]$ScriptOracle='',
    [switch]$VerifyDialogue,
    [switch]$UseRunning
)
$ErrorActionPreference='Stop'
$env:PYTHONUTF8='1'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$adb=Join-Path $ToolRoot 'platform-tools\adb.exe'
if (-not (Test-Path $adb)) {$adb=Join-Path $ToolRoot 'sdk\platform-tools\adb.exe'}
$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
$options=@{ToolRoot=$ToolRoot;OutputRoot=$OutputRoot;Device=$Device}
function Adb([string[]]$Arguments) {
    $result=& $adb -s $Device @Arguments
    if ($LASTEXITCODE -ne 0) {throw "ADB执行失败：$($Arguments[0])"}
    return $result
}
function Read-App([string]$Name) {return (Adb @('shell','run-as','org.pal4.port','cat',"files/$Name")) -join "`n"}
function Events {
    return @((Read-App 'media-events.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
}
function FrameFile([string]$Name) {
    $lines=(Read-App $Name).Split("`n")
    $result=@()
    for($i=0;$i -lt $lines.Count;$i++) {
        if(-not $lines[$i]){continue}
        try {$result+=($lines[$i] | ConvertFrom-Json)} catch {if($i -lt $lines.Count-1){throw}}
    }
    return $result
}
function ActionFrames {return @(FrameFile 'player-action-frames.jsonl')}
function GameFrames {return @(FrameFile 'game-frames.jsonl')}
function Status {
    $raw=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
    if ($LASTEXITCODE -ne 0) {return $null}
    try {return ($raw -join "`n") | ConvertFrom-Json} catch {return $null}
}
$soundSourceHash=(Get-FileHash $SoundFile).Hash.ToLowerInvariant()
$deviceSoundPath='/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/PALSound/WJ001.wav'
$deviceSoundHash=((Adb @('shell','sha256sum',$deviceSoundPath) -join ' ').Split(' ')[0]).ToLowerInvariant()
if($soundSourceHash -cne $deviceSoundHash){throw '设备WJ001与原声音文件哈希不符'}
# run-as 的 SELinux 域无法代表应用对外部存储的访问权限。
# 文件哈希在此核对，实际应用读取由后续 sound_queued 和输入哈希验证。
$hash=(Get-FileHash (Join-Path $OutputRoot 'app\outputs\apk\debug\app-debug.apk')).Hash
$packagePath=((Adb @('shell','pm','path','org.pal4.port') | Select-Object -First 1) -replace '^package:','').Trim()
$installed=((Adb @('shell','sha256sum',$packagePath) -join ' ').Split(' ')[0]).ToUpperInvariant()
if ($hash -cne $installed) {throw '已安装APK不是当前构建'}
# 开场影片前检查NPC缓存元数据，避免数分钟后才发现旧P4AR缺少包围球。
& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_scene_npcs_tests.exe') (Split-Path $ActorPackage -Parent) (Join-Path $OutputRoot 'assets') (Join-Path $OutputRoot 'prepared-data/N01-original-npcs.json') (Join-Path $OutputRoot 'prepared-data/N01-original-npc-pose.txt') 0.25 N01
if($LASTEXITCODE -ne 0){throw 'N01原NPC缓存或场景进场预检失败'}
$originalScriptPath='/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/script.cpk'
$originalScriptHash=(Get-FileHash $ScriptPackage -Algorithm SHA256).Hash
$deviceScriptHash=((Adb @('shell','sha256sum',$originalScriptPath) -join ' ').Split(' ')[0]).ToUpperInvariant()
if($originalScriptHash -cne $deviceScriptHash){throw '设备原始script.cpk与用户指定文件不一致'}
if(-not $ScriptOracle){$ScriptOracle=Join-Path $OutputRoot 'script-oracle/Release/pal4_script_oracle.exe'}
$q01Original=Join-Path $OutputRoot 'prepared-data/Q01-original.csb'
& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_package_tests.exe') $ScriptPackage Q01.csb $q01Original | Out-Null
if($LASTEXITCODE -ne 0){throw '原Q01 CSB提取失败'}
$q01LegacyTrace=@(& $ScriptOracle $q01Original --record Q01_N01_init 10100 '133=1,287=1,288=1')
if($LASTEXITCODE -ne 0){throw '原32位引擎Q01记录失败'}
$q01HostTrace=@(& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_csb_tests.exe') $ScriptPackage Q01.csb Q01_N01_init --execute 10100)
if($LASTEXITCODE -ne 0 -or ($q01HostTrace -join "`n") -cne ($q01LegacyTrace -join "`n")){throw '原Q01在32位旧引擎与64位兼容层的记录不一致'}
$q01LegacyTrace | Set-Content (Join-Path $OutputRoot 'emulator/csb-q01-legacy.trace') -Encoding utf8
$q01HostTrace | Set-Content (Join-Path $OutputRoot 'emulator/csb-q01-recording.trace') -Encoding utf8
$outdoorLegacyTrace=@(& $ScriptOracle $q01Original --record Q01_Q01_init 10100)
if($LASTEXITCODE -ne 0){throw '原32位室外入口记录失败'}
$outdoorHostTrace=@(& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_csb_tests.exe') $ScriptPackage Q01.csb Q01_Q01_init --execute 10100)
if($LASTEXITCODE -ne 0 -or ($outdoorHostTrace -join "`n") -cne ($outdoorLegacyTrace -join "`n")){throw '原室外入口在32位旧引擎与64位兼容层记录不符'}
$outdoorLegacyTrace | Set-Content (Join-Path $OutputRoot 'emulator/csb-q01-outdoor-legacy.trace') -Encoding utf8
$outdoorHostTrace | Set-Content (Join-Path $OutputRoot 'emulator/csb-q01-outdoor-recording.trace') -Encoding utf8
& python (Join-Path $PSScriptRoot '../tools/verify_csb_steps.py') $ScriptPackage (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_package_tests.exe') $ScriptOracle (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_csb_tests.exe') (Join-Path $OutputRoot 'emulator')
if($LASTEXITCODE -ne 0){throw '原CSB逐帧调度与32位ExecuteStep不符'}
$stepOracle=Get-Content (Join-Path $OutputRoot 'emulator/csb-original-steps-comparison.json') -Raw | ConvertFrom-Json
if(-not $stepOracle.passed -or $stepOracle.source_package_sha256 -cne $originalScriptHash.ToLowerInvariant()){throw '逐帧对照来源不符当前原包'}
$musicPackageHash=(Get-FileHash $MusicPackage -Algorithm SHA256).Hash
$deviceMusicPath='/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/Music/p23.smp'
$deviceMusicHash=((Adb @('shell','sha256sum',$deviceMusicPath) -join ' ').Split(' ')[0]).ToUpperInvariant()
if($musicPackageHash -cne $deviceMusicHash){throw '设备原始音乐包与用户指定文件不一致'}
$scenePackageHash=(Get-FileHash $ScenePackage -Algorithm SHA256).Hash
$worldPackageHash=(Get-FileHash $WorldPackage -Algorithm SHA256).Hash
$deviceScenePath='/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/scenedata.cpk'
$deviceWorldPath='/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/PALWorld/q01.cpk'
foreach($entry in @(@($deviceScenePath,$scenePackageHash),@($deviceWorldPath,$worldPackageHash))) {
    $actualHash=((Adb @('shell','sha256sum',$entry[0]) -join ' ').Split(' ')[0]).ToUpperInvariant()
    if($actualHash -cne $entry[1]){throw "设备场景原包不符：$($entry[0])"}
}
$actorPackageHash=(Get-FileHash $ActorPackage -Algorithm SHA256).Hash
$deviceActorPath='/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/palactor.cpk'
$deviceActorHash=((Adb @('shell','sha256sum',$deviceActorPath) -join ' ').Split(' ')[0]).ToUpperInvariant()
if($actorPackageHash -cne $deviceActorHash){throw '设备原始角色包与用户指定文件不一致'}
$objectPackageHash=(Get-FileHash $ObjectPackage -Algorithm SHA256).Hash
$deviceObjectHash=((Adb @('shell','sha256sum','/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/palobject.cpk') -join ' ').Split(' ')[0]).ToUpperInvariant()
if($objectPackageHash -cne $deviceObjectHash){throw '设备原始对象包与用户指定文件不一致'}
$originalAmf=Join-Path $OutputRoot 'prepared-data/J08-original.amf'
& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_package_tests.exe') $ActorPackage '101\J08.amf' $originalAmf
if($LASTEXITCODE -ne 0){throw '主机原AMF读取失败'}
$amfBytes=[IO.File]::ReadAllBytes($originalAmf)
$amfHex=[Convert]::ToHexString($amfBytes).ToLowerInvariant()
$amfTrigger=[BitConverter]::ToSingle($amfBytes,8+[BitConverter]::ToUInt32($amfBytes,0)+192)
$appUid=((Adb @('shell','cmd','package','list','packages','-U','org.pal4.port') -join '').Trim() -replace '^.*uid:','')
foreach($path in @('/sdcard/Android/data/org.pal4.port/files/PAL4','/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata',
    '/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/Music',
    '/sdcard/Android/data/org.pal4.port/files/PAL4/gamedata/PALWorld',$originalScriptPath,$deviceMusicPath,$deviceScenePath,$deviceWorldPath,$deviceActorPath)) {
    $access=((Adb @('shell','stat','-c','%u:%a',$path) -join '').Trim()).Split(':')
    $mode=[Convert]::ToInt32($access[1],8)
    $bits=if($access[0] -eq $appUid){($mode -shr 6) -band 7}else{$mode -band 7}
    $required=if($path.EndsWith('.cpk') -or $path.EndsWith('.smp')){4}else{5}
    if(($bits -band $required) -ne $required){throw "应用无法读取测试资源路径；请让应用创建目录后再复制文件：$path"}
}
$decodedMusic=Join-Path $OutputRoot 'emulator\music-source.mp3'
& (Join-Path $OutputRoot 'host-tests-msvc\Debug\pal4_portable_package_tests.exe') $MusicPackage p23.mp3 $decodedMusic | Out-Null
if($LASTEXITCODE -ne 0){throw '原始音乐独立读取失败'}
$decodedMusicHash=(Get-FileHash $decodedMusic -Algorithm SHA256).Hash.ToLowerInvariant()
$placementHostPath=Join-Path $OutputRoot 'prepared-data/placement-N01-host.json'
& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_world_tests.exe') `
    (Join-Path $OutputRoot 'assets/arena/Q01/N01/collision.p4c') (Join-Path $OutputRoot 'assets/actors/actor_101.p4a') $placementHostPath
if($LASTEXITCODE -ne 0){throw '原出生点主机地面查询失败'}
$cameraSourcePath=Join-Path $OutputRoot 'prepared-data/MC001-original.cam'
$cameraHostPath=Join-Path $OutputRoot 'prepared-data/camera-opening-host.json'
& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_package_tests.exe') $ScenePackage 'Q01\N01\MC001.cam' $cameraSourcePath
if($LASTEXITCODE -ne 0){throw '原镜头成员提取失败'}
& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_camera_tracks_tests.exe') $cameraSourcePath '001,002' $cameraHostPath
if($LASTEXITCODE -ne 0){throw '原镜头主机执行失败'}
$musicProbe=& ffprobe -v error -show_streams -show_format -of json $decodedMusic | ConvertFrom-Json
if($LASTEXITCODE -ne 0 -or $musicProbe.streams[0].codec_name -ne 'mp3'){throw '原音乐不是可识别MP3'}
if (-not $UseRunning) {
    & (Join-Path $PSScriptRoot 'android-dev.ps1') run @options -Scene level_N01 -Animation new_game | Out-Null
    if ($LASTEXITCODE -ne 0) {throw '新游戏启动失败'}
}
$nativeProcess=(Adb @('shell','pidof','org.pal4.port') -join '').Trim()
if (-not $nativeProcess) {throw '应用进程不存在'}
$deadline=[DateTime]::UtcNow.AddSeconds(330)
$initial=$null
while ([DateTime]::UtcNow -lt $deadline) {
    $data=Events
    $snapshot=Status
    if(-not $snapshot) {
        $startupLog=& $adb -s $Device shell run-as org.pal4.port cat files/runtime.log 2>$null
        if($LASTEXITCODE -eq 0 -and ($startupLog -join "`n") -match '(?m)^error=') {throw "新游戏初始化失败：$($startupLog[-1])"}
    }
    if ($snapshot.game_state -eq 'failed') {throw '当前新游戏已停止；请不带UseRunning启动完整验证'}
    $current=@($data | Where-Object {$_.event -eq 'prepared'} | Select-Object -Last 1)
    if ($current.Count -and $snapshot.fps -gt 0 -and $snapshot.game_state -eq 'suspended' -and
        $snapshot.media_waiting -and $snapshot.game_story -eq 0 -and
        $snapshot.media_generation -eq $current[0].generation -and
        -not @($data | Where-Object {$_.event -eq 'completed' -and $_.id -eq $current[0].id}).Count) {
        $initial=$current[0];break
    }
    Start-Sleep -Milliseconds 300
}
if (-not $initial) {throw '未发现正在播放的真实视频'}
$before=$snapshot
if ($before.game_state -ne 'suspended' -or -not $before.media_waiting -or $before.game_story -ne 0) {throw '视频未持有脚本等待'}
Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
Start-Sleep -Milliseconds 1200
$paused=@(Events | Where-Object {$_.event -eq 'paused' -and $_.id -eq $initial.id} | Select-Object -Last 1)
if (-not $paused.Count) {throw '切后台未暂停视频'}
$during=@(Events | Where-Object {$_.event -eq 'progress' -and $_.id -eq $initial.id} | Select-Object -Last 1)
if ($during.Count -and $during[0].uptime_ms -gt $paused[0].uptime_ms -and
    [Math]::Abs($during[0].position_ms-$paused[0].position_ms) -gt 250) {throw '后台播放位置继续推进'}
Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
Write-Output '已验证后台暂停，继续等待两段视频自然结束。'
$seen=0
$actionPauseVerified=$false
$soundPauseVerified=$false
$soundPause=$null
$actionPausedBefore=$null
$actionPausedAfter=$null
while ([DateTime]::UtcNow -lt $deadline) {
    $data=Events
    if (@($data | Where-Object {$_.event -eq 'failed' -or $_.event -eq 'cancelled'}).Count) {throw '媒体发生错误或被取消'}
    $finished=@($data | Where-Object {$_.event -eq 'completed'})
    if ($finished.Count -gt $seen) {Write-Output "自然播放完成：$($finished[-1].movie)";$seen=$finished.Count}
    $state=Status
    if(-not $actionPauseVerified -and $state.game_last_service -eq 245 -and $state.game_state -eq 'suspended') {
        $beforeActionFrames=@(ActionFrames)
        if(-not $beforeActionFrames.Count){throw '245等待未产生动作帧'}
        Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
        Start-Sleep -Milliseconds 300
        $actionPausedBefore=@(ActionFrames)[-1]
        Start-Sleep -Milliseconds 700
        $actionPausedAfter=@(ActionFrames)[-1]
        if($actionPausedBefore.script_state -ne 'suspended' -or $actionPausedBefore.action.playback.paused -or
            $actionPausedBefore.action.playback.time -ge $amfTrigger -or
            $actionPausedBefore.action.playback.time -ne $actionPausedAfter.action.playback.time -or
            $actionPausedBefore.action.playback.frames -ne $actionPausedAfter.action.playback.frames -or
            $actionPausedBefore.action.pose_checksum -ne $actionPausedAfter.action.pose_checksum) {throw '后台仍在推进动作或骨骼姿势'}
        Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
        $actionPauseVerified=$true
    }
    $soundProgress=@($data | Where-Object {$_.event -eq 'sound_progress' -and $_.id -eq 1} | Select-Object -Last 1)
    if(-not $soundPauseVerified -and $actionPauseVerified -and $soundProgress.Count -and $soundProgress[0].playing -and
        $soundProgress[0].position_ms -ge 100 -and $soundProgress[0].position_ms -le 800) {
        Adb @('shell','input','keyevent','KEYCODE_HOME')|Out-Null
        Start-Sleep -Milliseconds 300
        $soundPaused=@(Events | Where-Object {$_.event -eq 'sound_paused' -and $_.id -eq 1} | Select-Object -Last 1)
        $soundFrozenBefore=@(GameFrames)[-1]
        Start-Sleep -Milliseconds 700
        $soundFrozenAfter=@(GameFrames)[-1]
        $soundPausedProgress=@(Events | Where-Object {$_.event -eq 'sound_progress' -and $_.id -eq 1} | Select-Object -Last 1)
        if(-not $soundPaused.Count -or $soundPausedProgress[0].playing -or
            [Math]::Abs($soundPausedProgress[0].position_ms-$soundPaused[0].position_ms) -gt 50 -or
            $soundFrozenBefore.last_service -ne 239 -or $soundFrozenBefore.fade_alpha -le 0 -or $soundFrozenBefore.fade_alpha -ge 255 -or
            $soundFrozenBefore.frame -ne $soundFrozenAfter.frame -or $soundFrozenBefore.fade_elapsed -ne $soundFrozenAfter.fade_elapsed -or
            $soundFrozenBefore.fade_alpha -ne $soundFrozenAfter.fade_alpha) {throw '音效/淡入/脚本等待未在后台冻结'}
        $soundPause=@{paused=$soundPaused[0];progress=$soundPausedProgress[0];before=$soundFrozenBefore;after=$soundFrozenAfter}
        Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity')|Out-Null
        $soundPauseVerified=$true
        Write-Output '已验证原WJ001、淡入及脚本时钟在后台冻结。'
    }
    if ($state.game_state -eq 'failed') {throw '新游戏停在非预期服务'}
    if ($finished.Count -eq 2 -and $state.game_state -eq 'suspended' -and $state.game_last_service -eq 240) {break}
    if($finished.Count -eq 2 -and -not $soundPauseVerified){Start-Sleep -Milliseconds 200}else{Start-Sleep -Seconds 1}
}
if ($seen -ne 2 -or $state.game_last_service -ne 240 -or $state.game_state -ne 'suspended') {throw '未完成自然播放与脚本恢复'}
if(-not $soundPauseVerified){throw '没有在原WJ001播放期间完成后台暂停验证'}
$soundDeadline=[DateTime]::UtcNow.AddSeconds(10)
do {
    $data=Events
    if(@($data | Where-Object {$_.event -eq 'sound_failed'}).Count){throw '原音效播放失败'}
    $soundCompletions=@($data | Where-Object {$_.event -eq 'sound_completed'})
    if($soundCompletions.Count -eq 2){break}
    Start-Sleep -Milliseconds 100
}while([DateTime]::UtcNow -lt $soundDeadline)
if($soundCompletions.Count -ne 2){throw '两次原音效没有自然结束'}
$state=Status
$soundReport=Read-App 'sound-probe.json'|ConvertFrom-Json
if($soundReport.calls -ne 2 -or $soundReport.current_handle -ne 0 -or $soundReport.samples.Count -ne 2 -or
    @($soundReport.samples | Where-Object {$_.phase -ne 'completed' -or $_.member -cne 'WJ001.wav' -or $_.loops -ne 1}).Count) {throw '原音效生命周期/次数状态不符'}
foreach($sample in $soundReport.samples) {
    $queued=@($data | Where-Object {$_.event -eq 'sound_queued' -and $_.id -eq $sample.handle})
    $prepared=@($data | Where-Object {$_.event -eq 'sound_prepared' -and $_.id -eq $sample.handle})
    $played=@($data | Where-Object {$_.event -eq 'sound_progress' -and $_.id -eq $sample.handle -and $_.playing})
    $complete=@($data | Where-Object {$_.event -eq 'sound_completed' -and $_.id -eq $sample.handle})
    # EGL恢复可阻塞UI采样回调，漏掉尾段playing=true的progress；保留实际
    # 正向播放样本要求，并用MediaPlayer自然OnCompletion的终点核对整段播放。
    if($queued.Count -ne 1 -or $queued[0].sha256 -cne $soundSourceHash -or $queued[0].bytes -ne (Get-Item $SoundFile).Length -or
        $prepared.Count -ne 1 -or $prepared[0].audio_tracks -ne 1 -or [Math]::Abs($prepared[0].duration_ms-1892.562) -gt 50 -or
        $played.Count -lt 3 -or $complete.Count -ne 1 -or $complete[0].passes -ne 1 -or
        @($played | Where-Object {$_.position_ms -gt 0}).Count -lt 3 -or
        $complete[0].position_ms -lt 1000 -or [Math]::Abs($complete[0].position_ms-$prepared[0].duration_ms) -gt 50 -or
        $sample.codec -ne 1 -or $sample.channels -ne 1 -or $sample.bits -ne 16 -or $sample.sample_rate -ne 22050) {throw '实际音效原字节、PCM轨道、播放位置或自然结束不符'}
}
$fadeFrames=@(GameFrames | Where-Object {$_.calls -ge 25 -and $_.fade_alpha -gt 0 -and $_.fade_alpha -lt 255})
if($fadeFrames.Count -lt 3 -or $state.fade_alpha -ne 0 -or $state.fade_active){throw '原292淡入未完成'}
foreach($frame in $fadeFrames) {
    $gain=1-[Math]::Floor($frame.fade_alpha)/255
    for($axis=0;$axis -lt 3;$axis++){if([Math]::Abs($frame.after[$axis]-$frame.before[$axis]*$gain) -gt 2){throw '原淡入实际GPU像素不符'}}
}
$visibleCapture=Join-Path $OutputRoot 'emulator/newgame-visible.png'
Adb @('shell','screencap','-p','/data/local/tmp/pal4-visible.png')|Out-Null
Adb @('pull','/data/local/tmp/pal4-visible.png',$visibleCapture)|Out-Null
$manifest=Get-Content (Join-Path $OutputRoot 'assets\movies\manifest.json') -Raw | ConvertFrom-Json
$movieEvidence=@()
foreach ($movie in $manifest.movies) {
    $selected=@($data | Where-Object {$_.movie -eq $movie.original})
    $prepared=@($selected | Where-Object {$_.event -eq 'prepared'})
    $completed=@($selected | Where-Object {$_.event -eq 'completed'})
    $started=@($selected | Where-Object {$_.event -eq 'started'})
    $progress=@($selected | Where-Object {$_.event -eq 'progress'})
    if ($prepared.Count -ne 1 -or $completed.Count -ne 1 -or -not $started.Count) {throw '视频重复准备或缺少真实完成通知'}
    if ($prepared[0].width -ne 800 -or $prepared[0].height -ne 600 -or
        $prepared[0].audio_tracks -ne 1 -or $prepared[0].video_tracks -ne 1 -or
        [Math]::Abs($prepared[0].duration_ms-$movie.duration_seconds*1000) -gt 100) {throw '播放器实际媒体信息不符'}
    $duration=$prepared[0].duration_ms
    if ($completed[0].uptime_ms-$started[0].uptime_ms -lt $duration-1500 -or
        $completed[0].position_ms -lt $duration-1500 -or $completed[0].texture_frames -lt 20 -or
        @($progress | Where-Object {$_.nonblack -gt 0}).Count -lt 3 -or
        @($progress.pixel_crc | Select-Object -Unique).Count -lt 3 -or
        -not @($selected | Where-Object {$_.event -eq 'rendering'}).Count) {throw '缺少完整时长、真实画面或自然结束证据'}
    $movieEvidence+=@{movie=$movie.original;prepared=$prepared[0];completed=$completed[0];samples=$progress.Count}
}
$resumed=@($data | Where-Object {$_.event -eq 'started' -and $_.id -eq $initial.id -and $_.uptime_ms -gt $paused[0].uptime_ms})
if (-not $resumed.Count -or $state.context_generation -le $before.context_generation) {throw '未验证视频及EGL恢复'}
if ($state.movies_completed -ne 2 -or $state.game_calls -ne 29 -or $state.game_story -ne 10100 -or $state.music_paused -or $state.music_started -ne 1 -or
    $state.movie_flags -ne ($before.movie_flags -bor 1) -or $state.settings_writes -ne 1 -or
    $state.gl_error -ne 0 -or -not $state.gpu_overlay_contract) {throw '播放结束后的原生状态不符'}
if (-not $state.players_prepared -or $state.upgrade_records -ne 396 -or -not $state.controller_initialized) {throw '四槽玩家或控制器未初始化'}
$players=Read-App 'players-probe.json' | ConvertFrom-Json
$playerReport=Join-Path $OutputRoot 'emulator\players-verification-input.json'
$players | ConvertTo-Json -Depth 8 | Set-Content $playerReport -Encoding utf8
& python (Join-Path $PSScriptRoot '..\tools\verify_player_report.py') (Join-Path $OutputRoot 'prepared-data\roles.json') `
    $playerReport (Join-Path $OutputRoot 'assets\actors')
if ($LASTEXITCODE -ne 0) {throw '真实玩家属性核对失败'}
$runtimeLog=Read-App 'runtime.log'
if($runtimeLog -notmatch 'original CSB loaded module=script member=script.csb bytes=' -or
    $runtimeLog -notmatch 'original CSB loaded module=Q01 bytes=') {throw '新游戏或场景入口未使用原包CSB'}
$deviceScriptHashAfter=((Adb @('shell','sha256sum',$originalScriptPath) -join ' ').Split(' ')[0]).ToUpperInvariant()
if($deviceScriptHashAfter -cne $originalScriptHash){throw '执行期间原始脚本包发生变化'}
if ($runtimeLog -match 'NewGame stopped:|dialog UI failed:' -or $runtimeLog -notmatch 'original music member=p23.mp3 bytes=') {throw '原脚本或对白界面出错'}
$initialDialog=Read-App 'dialog-probe.json' | ConvertFrom-Json
if(-not $initialDialog.visible -or -not $initialDialog.configured -or $initialDialog.id -ne 1 -or $initialDialog.shown -ne $initialDialog.characters){throw '首条对白尚未实际配置/显示完成'}
$initialNpcs=Read-App 'scene-npcs-probe.json' | ConvertFrom-Json
$initialDistance=Read-App 'atomic-distance-probe.json' | ConvertFrom-Json
if(-not $state.gpu_atomic_appearance_contract -or -not $initialDistance.engine.enabled -or $initialDistance.engine.threshold -ne 1200 -or $initialDistance.engine.changes -ne 1 -or $initialDistance.npcs[0].frames -le 0 -or $initialDistance.npcs[0].callbacks -ne 9 -or $initialDistance.players[0].callbacks -ne 131){throw 'N01未实际消费原8450启用状态或逐Atomic姿势'}
$initialNpc=$initialNpcs.npcs[0]
if($initialNpcs.calls -ne 0 -or $initialNpcs.npcs.Count -ne 1 -or $initialNpc.resource -cne '201J' -or $initialNpc.active -ne 1 -or -not $initialNpc.drawable -or -not $initialNpc.collision_bound -or $initialNpc.animation.action -cne 'J01' -or $state.npc_draws -ne 1 -or $state.npc_triangles -ne 1522){throw 'N01原NPC未实际进入场景或提交绘制'}
$initialNpcTime=$initialNpc.sample_time.ToString('R',[Globalization.CultureInfo]::InvariantCulture)
$initialNpcHost=Join-Path $OutputRoot 'prepared-data/N01-device-time-npcs.json'
& (Join-Path $OutputRoot 'host-tests-msvc/Debug/pal4_portable_scene_npcs_tests.exe') (Split-Path $ActorPackage -Parent) (Join-Path $OutputRoot 'assets') $initialNpcHost (Join-Path $OutputRoot 'prepared-data/N01-device-time-npc-pose.txt') $initialNpcTime N01
if($LASTEXITCODE -ne 0){throw 'N01原NPC同时间主机采样失败'}
$initialNpcExpected=(Get-Content $initialNpcHost -Raw | ConvertFrom-Json).npcs[0]
$initialNpcError=[Math]::Abs($initialNpcExpected.pose_checksum-$initialNpc.pose_checksum)
if($initialNpcError -gt [Math]::Max(.01,[Math]::Abs($initialNpc.pose_checksum)*1e-6) -or $initialNpc.collision_face -ne $initialNpcExpected.collision_face -or ($initialNpc.position -join ',') -cne ($initialNpcExpected.position -join ',')){throw 'N01原NPC同时间姿势、碰撞面或原位置不符'}
$placement=Read-App 'player-placement-probe.json' | ConvertFrom-Json
$placementHost=Get-Content $placementHostPath -Raw | ConvertFrom-Json
if($placement.calls -ne 1 -or -not $placement.completed -or $placement.phase -ne 'submitted' -or
    -not $placement.floor_updated -or -not $placement.grid_updated -or $placement.waits -ne 1 -or $placement.active_child -ne 0 -or
    ($placement.requested -join ',') -cne '7,7,-22' -or ($placement.position -join ',') -cne '7,7,-22' -or
    [Math]::Abs($placement.above-$placementHost.above) -gt 0.0001 -or [Math]::Abs($placement.below-$placementHost.below) -gt 0.0001 -or
    [Math]::Abs($placement.floor.y-$placementHost.floor_y) -gt 0.00001 -or $placement.floor.triangle -ne $placementHost.triangle) {throw '250位置提交或包围球范围地面查询不符'}
$floor=Read-App 'floor-attributes-probe.json' | ConvertFrom-Json
if(-not $floor.has_colors -or $floor.updates -ne 1 -or $floor.sampled_color -ne 4288230144 -or
    $floor.current_color -ne 4278190080 -or $floor.previous_color -ne 0 -or $floor.alpha -ne 255 -or
    $floor.callbacks -ne 1 -or $floor.sound_path -cne 'gamedata\palSound\WF013.wav' -or
    $state.temperature_floor_selection -ne 4 -or -not $state.minimap_absence_verified) {throw '真实地面颜色/声音标识/温度选择回调或无地图层分支不符'}
for($i=0;$i -lt 4;$i++) {
    if($players.players[$i].bind_sphere.Count -ne 4 -or $players.players[$i].bind_sphere[3] -le 0) {throw '原Atomic包围球缺失'}
}
$equipment=Read-App 'player-equipment-probe.json' | ConvertFrom-Json
$equipmentInput=Join-Path $OutputRoot 'emulator/equipment-verification-input.json'
$equipment | ConvertTo-Json -Depth 16 | Set-Content $equipmentInput -Encoding utf8
$equipmentSource=Get-Content (Join-Path $OutputRoot 'prepared-data/equipment.json') -Raw | ConvertFrom-Json
$roleSource=Get-Content (Join-Path $OutputRoot 'prepared-data/roles.json') -Raw | ConvertFrom-Json
if($equipmentSource.source_sha256 -cne $roleSource.source_sha256 -or
    (Get-FileHash (Join-Path $OutputRoot 'assets/data/equipment.p4e')).Hash.ToLowerInvariant() -cne $equipmentSource.cache_sha256) {throw '装备缓存不是相同原数据库的当前转换结果'}
& python (Join-Path $PSScriptRoot '../tools/verify_equipment_report.py') (Join-Path $OutputRoot 'prepared-data/equipment.json') $playerReport $equipmentInput
if($LASTEXITCODE -ne 0){throw '两次开场装备的实例/槽位/属性不符原表'}
$cameraTrack=Read-App 'camera-track-probe.json' | ConvertFrom-Json
$cameraFrames=@((Read-App 'camera-frames.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
$cameraInput=Join-Path $OutputRoot 'emulator/camera-verification-input.json'
$cameraFramesInput=Join-Path $OutputRoot 'emulator/camera-frames-input.json'
$cameraTrack | ConvertTo-Json -Depth 12 | Set-Content $cameraInput -Encoding utf8
ConvertTo-Json -InputObject $cameraFrames -Depth 12 | Set-Content $cameraFramesInput -Encoding utf8
$cameraContinuation=Join-Path $OutputRoot 'emulator/camera-continuation-input.json'
$state | ConvertTo-Json -Depth 16 | Set-Content $cameraContinuation -Encoding utf8
& python (Join-Path $PSScriptRoot '../tools/verify_camera_report.py') $cameraSourcePath $cameraHostPath $cameraInput $cameraFramesInput --opening --dialogue --original-steps --continuation $cameraContinuation
if($LASTEXITCODE -ne 0){throw '原镜头记录、任务阶段、等待或渲染矩阵核对失败'}
$action=Read-App 'player-action-probe.json' | ConvertFrom-Json
$actionFrames=@(ActionFrames)
$movingFrames=@($actionFrames | Where-Object {$_.script_state -eq 'suspended' -and $_.action.playback.time -gt 0 -and $_.action.playback.time -lt $amfTrigger})
if(-not $actionPauseVerified -or $action.calls -ne 1 -or $action.active_handlers -ne 0 -or $action.completed_handlers -ne 1 -or
    $action.player -ne 0 -or $action.execute_flag -ne -1 -or $action.wait_mode -ne 1 -or
    $action.playback.action -cne 'J08' -or -not $action.playback.paused -or $action.playback.message -cne 'hold' -or
    $action.playback.hold_events -ne 1 -or $action.playback.time -lt $amfTrigger -or $action.playback.time -gt $amfTrigger+0.051 -or
    $action.wait_elapsed -lt $amfTrigger -or $action.playback.amf.member -cne '101\J08.amf' -or
    $action.playback.amf.bytes -ne $amfBytes.Length -or $action.playback.amf.source_hex -cne $amfHex -or
    $action.playback.amf.events.Count -ne 1 -or $action.playback.amf.events[0].message -cne 'HOLD' -or
    [Math]::Abs($action.playback.amf.events[0].trigger-$amfTrigger) -gt 0.000001 -or
    $action.playback.amf.events[0].fired -ne 1 -or $movingFrames.Count -lt 3 -or
    @($movingFrames.action.pose_checksum | Select-Object -Unique).Count -lt 3) {throw '245未按原AMF一次HOLD完成等待或没有实际骨骼姿势推进'}
$rotation=Read-App 'player-rotation-probe.json' | ConvertFrom-Json
$notifications=@(Read-App 'player-notifications-probe.json' | ConvertFrom-Json)
$ready=Read-App 'arena-ready-probe.json' | ConvertFrom-Json
$permissions=Read-App 'system-ui-permissions-probe.json' | ConvertFrom-Json
if($rotation.calls -ne 1 -or -not $rotation.completed -or $rotation.requested -ne 180 -or
    ($rotation.rotation -join ',') -cne '0,180,0' -or $rotation.waits -ne 1 -or
    # 250的phase 1由placement.waits核对；原步进跨帧后它已被Process清理。
    # 253提交时应只保留本次phase 2，不要求两次调用的通知跨帧共存。
    $notifications.Count -ne 1 -or $notifications[0].phase -ne 2 -or
    @($notifications | Where-Object {$_.name -cne 'Player-TIANHE-Player-Movment' -or -not $_.closed -or $_.mode -ne 0}).Count) {throw '253朝向或共享通知的阶段/关闭状态不符'}
if($ready.calls -ne 1 -or -not $ready.completed -or $ready.ready -ne 1 -or $ready.restoring -ne 0 -or
    $ready.input_calls -ne 2 -or $ready.pet_calls -ne 1 -or $ready.grid_calls -ne 1 -or
    $ready.timestamps.Count -ne 3 -or $ready.timestamps[0] -eq 0 -or
    ($ready.timestamps | Select-Object -Unique).Count -ne 1) {throw '66场景就绪流程或时钟写入不符'}
if($permissions.calls -ne 2 -or ($permissions.writes.entry -join ',') -cne '20,19,12' -or
    ($permissions.writes.value -join ',') -cne '0,1,0' -or
    ($state.game_entries.entry -join ',') -cne '12,19,20' -or ($state.game_entries.value -join ',') -cne '0,1,0') {throw '160/157权限写入未落实到游戏状态'}
$cameraSnapshot=Read-App 'game-camera-probe.json';$gameCamera=$cameraSnapshot | ConvertFrom-Json
if(-not $state.game_camera_bound -or -not $gameCamera.original_matrix_bound -or -not $gameCamera.static_world_collision_bound -or
    $gameCamera.cameras.Count -ne 4 -or $gameCamera.cameras[0].collision -or $gameCamera.cameras[1].collision -or
    -not $gameCamera.cameras[2].collision -or -not $gameCamera.cameras[3].collision -or $gameCamera.cameras[0].distance -le 0) {throw '原始相机矩阵或103碰撞开关不符'}
$playerControl=Read-App 'player-control-probe.json' | ConvertFrom-Json
if($playerControl.players.Count -ne 4 -or $playerControl.leader -ne 0 -or $state.player_leader -ne 0 -or
    @($playerControl.players | Where-Object {$_.auto_seek}).Count -ne 0 -or
    @($state.player_auto_seek | Where-Object {$_}).Count -ne 0 -or
    -not $playerControl.players[0].active) {throw '70队长或105跟随状态不符'}
for($i=0;$i -lt 4;$i++) {
    if($playerControl.players[$i].script_index -ne $i -or $playerControl.players[$i].script_priority -ne $i) {throw '相同队长调用改变了原排序字段'}
}
$playerLock=Read-App 'player-lock-probe.json' | ConvertFrom-Json
if($playerLock.controller.enabled -or $playerLock.controller.reset_count -ne 1 -or $playerLock.controller.animation_scale -ne 1 -or
    -not $playerLock.controller.actor_selected -or -not $playerLock.controller.database_actor_selected -or
    $playerLock.controller.motion_active -or $playerLock.controller.motion_pending -or -not $playerLock.controller.motion_reached -or
    $playerLock.ui.hud_visible -or $playerLock.ui.jump_hint_visible -or $playerLock.ui.progress_visible -or
    $playerLock.ui.scene_events -ne 1 -or $playerLock.ui.interaction_resets -ne 1 -or -not $playerLock.ui.default_cursor -or
    -not $playerLock.monsters_verified_empty -or -not $playerLock.monster_pursuit_stopped -or
    $state.controller_enabled -or $state.controller_resets -ne 1 -or $state.hud_visible -or
    $state.ui_scene_events -ne 1 -or $state.ui_interaction_resets -ne 2) {throw '74控制器重置、空怪物集合或界面隐藏状态不符'}
$controller=Read-App 'controller-probe.json'   | ConvertFrom-Json
$controllerInput=Join-Path $OutputRoot 'emulator\controller-verification-input.json'
$controller | ConvertTo-Json -Depth 8 | Set-Content $controllerInput -Encoding utf8
& python (Join-Path $PSScriptRoot '..\tools\verify_controller_report.py') $controllerInput `
    (Join-Path $OutputRoot 'assets\controllers\JDumy.json') --width $state.width --height $state.height
if ($LASTEXITCODE -ne 0) {throw '真实控制器初始状态核对失败'}
if (-not $state.scene_assets_loaded -or $state.scene_initializers -ne 1 -or $state.script_stack_depth -ne 2 -or
    $state.arena_world -ne 'Q01' -or $state.arena_scene -ne 'N01' -or -not $state.arena_player_bound) {throw '真实场景与玩家绑定不符'}
$arena=Read-App 'arena-probe.json' | ConvertFrom-Json
$arenaInput=Join-Path $OutputRoot 'emulator\arena-verification-input.json'
$arena | ConvertTo-Json -Depth 16 | Set-Content $arenaInput -Encoding utf8
& python (Join-Path $PSScriptRoot '..\tools\verify_arena_report.py') (Join-Path $OutputRoot 'assets\arena\Q01\N01\manifest.json') $arenaInput
if ($LASTEXITCODE -ne 0) {throw '真实N01场景资源核对失败'}
$sceneController=Read-App 'arena-controller-probe.json' | ConvertFrom-Json
if (-not $sceneController.actor_selected -or -not $sceneController.database_actor_selected -or $sceneController.event_mode -ne 0) {throw '场景控制器未选择室内玩家'}
$actual=@((Read-App 'runtime.log').Split("`n") | Where-Object {$_ -like 'game call *'} | ForEach-Object {$_.Substring(5).TrimEnd("`r")})
$expected=@(Get-Content (Join-Path $OutputRoot 'assets\scripts\NewGame.trace'))
$expected=@($expected | Where-Object {$_ -like 'call *'})
$expected+=@($q01LegacyTrace | Where-Object {$_ -like 'call *'} | Select-Object -First 21)
if (($actual -join "`n") -cne ($expected -join "`n")) {throw '实际调用顺序不符原NewGame'}
if ($nativeProcess -ne (Adb @('shell','pidof','org.pal4.port') -join '').Trim()) {throw '播放期间进程改变'}
$musicDeadline=[DateTime]::UtcNow.AddSeconds(15)
do {
    $data=Events
    if(@($data | Where-Object {$_.event -eq 'music_failed'}).Count){throw '实际音乐播放失败'}
    $musicSamples=@($data | Where-Object {$_.event -eq 'music_progress' -and $_.playing})
    if($musicSamples.Count -ge 3){break}
    Start-Sleep -Milliseconds 250
} while([DateTime]::UtcNow -lt $musicDeadline)
$musicQueued=@($data | Where-Object {$_.event -eq 'music_queued'})
$musicPrepared=@($data | Where-Object {$_.event -eq 'music_prepared'})
if($musicQueued.Count -ne 1 -or $musicPrepared.Count -ne 1 -or $musicSamples.Count -lt 3){throw '缺少音乐实际播放样本'}
if($musicQueued[0].sha256 -cne $decodedMusicHash -or $musicQueued[0].bytes -ne (Get-Item $decodedMusic).Length -or
    $musicQueued[0].fade_in_seconds -ne 0 -or $musicQueued[0].fade_out_seconds -ne 1 -or $musicQueued[0].restore_fade_bits -ne 0x40200000 -or
    -not $musicPrepared[0].loop -or $musicPrepared[0].audio_tracks -ne 1 -or $musicPrepared[0].audio_session -le 0 -or
    [Math]::Abs($musicPrepared[0].duration_ms-[double]$musicProbe.format.duration*1000) -gt 1000 -or
    $musicSamples[-1].position_ms-$musicSamples[0].position_ms -lt 1000 -or
    -not @($musicSamples | Where-Object {$_.metrics -match 'audio/mpeg|mp3'}).Count) {throw '音乐字节、参数、实际解码或播放位置不符'}
Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
Start-Sleep -Milliseconds 1000
$backgroundMusic=Events
$musicPaused=@($backgroundMusic | Where-Object {$_.event -eq 'music_paused'} | Select-Object -Last 1)
$musicStopped=@($backgroundMusic | Where-Object {$_.event -eq 'music_progress' -and -not $_.playing} | Select-Object -Last 1)
if($musicPaused.Count -ne 1 -or $musicStopped.Count -ne 1 -or
    [Math]::Abs($musicStopped[0].position_ms-$musicPaused[0].position_ms) -gt 150){throw '音乐后台暂停位置不符'}
Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
$sceneDeadline=[DateTime]::UtcNow.AddSeconds(30)
$sceneResume=$null
while ([DateTime]::UtcNow -lt $sceneDeadline) {
    $sceneResume=Status
    if ($sceneResume.context_generation -gt $state.context_generation -and $sceneResume.scene_assets_loaded -and $sceneResume.fps -gt 0) {break}
    Start-Sleep -Milliseconds 200
}
if ($sceneResume.context_generation -le $state.context_generation) {throw '真实场景恢复后未生成新上下文的健康帧'}
if (-not $sceneResume.arena_player_bound -or
    $sceneResume.game_calls -ne 29 -or $sceneResume.game_last_service -ne 240 -or -not $sceneResume.game_camera_bound -or $sceneResume.music_started -ne 1 -or $sceneResume.scene_initializers -ne 1 -or
    $sceneResume.script_stack_depth -ne 2 -or $sceneResume.gl_error -ne 0 -or $sceneResume.game_story -ne 10100 -or
    $nativeProcess -ne (Adb @('shell','pidof','org.pal4.port') -join '').Trim()) {throw '真实场景EGL恢复改变了玩家或脚本状态'}
if((Read-App 'game-camera-probe.json') -cne $cameraSnapshot){throw 'EGL恢复改写了103相机调用快照'}
if($sceneResume.player_leader -ne 0 -or @($sceneResume.player_auto_seek | Where-Object {$_}).Count -ne 0 -or
    $sceneResume.game_camera.cameras[0].collision -or $sceneResume.game_camera.cameras[1].collision -or
    -not $sceneResume.game_camera.cameras[2].collision -or -not $sceneResume.game_camera.cameras[3].collision) {throw 'EGL恢复改变了实际玩家或相机开关'}
if($sceneResume.controller_enabled -or $sceneResume.controller_resets -ne 1 -or $sceneResume.hud_visible -or
    $sceneResume.ui_scene_events -ne 1 -or $sceneResume.ui_interaction_resets -ne 2) {throw 'EGL恢复改变了74的控制器或界面状态'}
if(($sceneResume.floor_attributes | ConvertTo-Json -Compress) -cne ($state.floor_attributes | ConvertTo-Json -Compress) -or
    $sceneResume.temperature_floor_selection -ne 4 -or -not $sceneResume.minimap_absence_verified) {throw 'EGL恢复改变了地面属性或温度选择'}
if($sceneResume.player_rotation.calls -ne 1 -or -not $sceneResume.player_rotation.completed -or $sceneResume.player_rotation.waits -ne 0 -or
    ($sceneResume.player_rotation.rotation -join ',') -cne '0,180,0' -or
    ($sceneResume.arena_ready | ConvertTo-Json -Compress) -cne ($ready | ConvertTo-Json -Compress) -or
    ($sceneResume.system_ui_permissions | ConvertTo-Json -Compress) -cne ($permissions | ConvertTo-Json -Compress)) {throw 'EGL恢复改变了253/66或系统权限状态'}
if(($sceneResume.player_equipment | ConvertTo-Json -Depth 16 -Compress) -cne ($equipment | ConvertTo-Json -Depth 16 -Compress)){throw 'EGL恢复改变了装备实例、槽位或有效属性'}
if(($sceneResume.camera_track | ConvertTo-Json -Depth 12 -Compress) -cne (($cameraTrack | Select-Object * -ExcludeProperty source_hex) | ConvertTo-Json -Depth 12 -Compress)){throw 'EGL恢复改变了镜头状态或重复完成'}
if($sceneResume.player_action.calls -ne 1 -or $sceneResume.player_action.active_handlers -ne 0 -or $sceneResume.player_action.completed_handlers -ne 1 -or
    $sceneResume.player_action.playback.time -ne $action.playback.time -or $sceneResume.player_action.playback.hold_events -ne 1 -or
    $sceneResume.player_action.pose_checksum -ne $action.pose_checksum) {throw 'EGL恢复改变了HOLD姿势或重复动作完成'}
if(($sceneResume.placement.position -join ',') -cne '7,7,-22' -or $sceneResume.placement.phase -ne 'submitted' -or
    -not $sceneResume.placement.completed -or $sceneResume.placement.calls -ne 1 -or $sceneResume.placement.waits -ne 0) {throw 'EGL恢复改变了250的实际位置或执行阶段'}
$musicResumeDeadline=[DateTime]::UtcNow.AddSeconds(10)
do {
    $data=Events
    $musicResumed=@($data | Where-Object {$_.event -eq 'music_progress' -and $_.playing -and $_.uptime_ms -gt $musicPaused[0].uptime_ms})
    if($musicResumed.Count -and $musicResumed[-1].position_ms -gt $musicPaused[0].position_ms+500){break}
    Start-Sleep -Milliseconds 250
} while([DateTime]::UtcNow -lt $musicResumeDeadline)
if(-not $musicResumed.Count -or $musicResumed[-1].position_ms -le $musicPaused[0].position_ms+500 -or
    @($data | Where-Object {$_.event -eq 'music_prepared'}).Count -ne 1){throw '音乐恢复后未继续原播放位置'}
$dialogueProgress=$null
if($VerifyDialogue){
    & (Join-Path $PSScriptRoot 'verify-dialogue.ps1') -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -ObjectPackage $ObjectPackage -ScenePackage $ScenePackage
    if($LASTEXITCODE -ne 0){throw '对白输入与分页流程失败'}
    $dialogueProgress=Get-Content (Join-Path $OutputRoot 'emulator/dialogue-verification.json') -Raw | ConvertFrom-Json
}
$committed=(Adb @('shell','run-as','org.pal4.port','base64','files/pal4-port.set') -join '').Trim()
$settingsBytes=[Convert]::FromBase64String($committed)
if ($settingsBytes.Length -ne 20 -or [Text.Encoding]::ASCII.GetString($settingsBytes,0,4) -ne 'P4ST' -or
    [BitConverter]::ToUInt32($settingsBytes,4) -ne 2 -or [BitConverter]::ToUInt32($settingsBytes,8) -ne $state.movie_flags -or [BitConverter]::ToUInt32($settingsBytes,12) -ne [uint32]$state.tutorials_enabled) {throw '实际设置文件不符'}
& (Join-Path $PSScriptRoot 'android-dev.ps1') run @options -Scene level_N01 | Out-Null
if ($LASTEXITCODE -ne 0) {throw '持久化重启检查失败'}
$restartDeadline=[DateTime]::UtcNow.AddSeconds(30)
$reloaded=$null
while ([DateTime]::UtcNow -lt $restartDeadline) {
    $reloaded=Status
    if ($reloaded.fps -gt 0 -and -not $reloaded.game_started) {break}
    Start-Sleep -Milliseconds 200
}
if ($reloaded.movie_flags -ne $state.movie_flags -or $reloaded.gl_error -ne 0 -or $reloaded.settings_writes -ne 0) {throw '影片标记未在重启后恢复'}
$afterRestart=(Adb @('shell','run-as','org.pal4.port','base64','files/pal4-port.set') -join '').Trim()
if ($committed -cne $afterRestart) {throw '重启读取改变了已提交设置'}
$restartProcess=(Adb @('shell','pidof','org.pal4.port') -join '').Trim()
if ($restartProcess -eq $nativeProcess) {throw '持久化检查没有真正重启进程'}
$report=@{device=$Device;process=$nativeProcess;apk_sha256=$hash;verified_utc=[DateTime]::UtcNow.ToString('o');
    initial_npcs=$initialNpcs;initial_atomic_distance=$initialDistance;initial_npc_pose=@{sample_time=$initialNpc.sample_time;absolute_error=$initialNpcError;original_sdk_parity_proven=$false};
    original_csb=@{path=$originalScriptPath;sha256=$originalScriptHash;newgame_executed=$true;q01_entered=$true;restored_source_used_for_game=$false};
    q01_recording_oracle=@{csb_sha256=(Get-FileHash $q01Original).Hash;calls=@($q01LegacyTrace | Where-Object {$_ -like 'call *'}).Count;trace_equal=$true;query_fixture=@{'133'=1;'287'=1;'288'=1};game_services_bound=$false};
    original_actor=@{sha256=$actorPackageHash;amf_member="101\J08.amf";amf_sha256=(Get-FileHash $originalAmf).Hash};
    original_objects=@{sha256=$objectPackageHash};
    original_steps=$stepOracle;
    minimap_packages=@{scene_sha256=$scenePackageHash;world_sha256=$worldPackageHash;absence_verified=$state.minimap_absence_verified};
    music=@{source_package_sha256=$musicPackageHash;decoded_sha256=$decodedMusicHash;original_probe=$musicProbe;queued=$musicQueued[0];prepared=$musicPrepared[0];samples=$musicSamples;paused=$musicPaused[0];resumed=$musicResumed[-1]};
    initial_dialog=$initialDialog;dialogue_progress=$dialogueProgress;sound=$soundReport;sound_pause=$soundPause;sound_source_sha256=$soundSourceHash;fade_in_frames=$fadeFrames;visible_capture=$visibleCapture;game_camera=$gameCamera;camera_track=$cameraTrack;camera_frames=$cameraFrames;player_control=$playerControl;player_lock=$playerLock;placement=$placement;placement_host=$placementHost;floor_attributes=$floor;rotation=$rotation;notifications=$notifications;arena_ready=$ready;system_ui_permissions=$permissions;player_equipment=$equipment;equipment_source=@{source_sha256=$equipmentSource.source_sha256;cache_sha256=$equipmentSource.cache_sha256};player_action=$action;action_pause=@{before=$actionPausedBefore;after=$actionPausedAfter};action_frames=$actionFrames;
    movies=$movieEvidence;paused=$paused[0];resumed=$resumed;events=$data;initial_state=$before;final_state=$state;actual_calls=$actual;players=$players;controller=$controller;arena=$arena;scene_controller=$sceneController;scene_resume=$sceneResume;
    persistence=@{bytes_base64=$committed;restarted_process=$restartProcess;reloaded=$reloaded};
    boundary='原CSB已装载N01、播放P23并关闭Main/ScriptCamera碰撞，渲染使用原相机矩阵；执行同队长70及关闭自动跟随105；执行74重置控制器并隐藏界面状态；250完成位置提交、原色属性/温度选择回调、无地图层分支与通知；253完成旋转与阶段2通知；66完成场景就绪；160/157写入权限；245真实J08骨骼动画在原AMF的HOLD事件暂停并恢复CSB；109创建3586/3501两个独立装备实例、写入槽位并重算属性；287读取原MC001.cam，288按原立即模式及三阶段任务完成001，实际渲染矩阵和等待恢复通过；两次133播放原WJ001，292完成淡入，239倒计时后288实际插值002并恢复CSB；CP936解码后实际显示240首条中文对白并等待确认；其余对白、实体绘制与战斗尚未完整接入';chapter_gameplay_validated=$false}
if (-not $ReportPath) {$ReportPath=Join-Path $OutputRoot 'emulator\media-verification.json'}
New-Item -ItemType Directory -Force (Split-Path $ReportPath -Parent) | Out-Null
$report | ConvertTo-Json -Depth 12 | Set-Content $ReportPath -Encoding utf8
"视频自然结束、音轨、画面、后台暂停与脚本恢复验证通过：$ReportPath"
