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
$options=@{ToolRoot=$ToolRoot;OutputRoot=$OutputRoot;Device=$Device}
function Adb([string[]]$Arguments) {
    $result=& $adb -s $Device @Arguments
    if ($LASTEXITCODE -ne 0) { throw "ADB执行失败：$($Arguments[0])" }
    return $result
}
function Read-App([string]$Name) {return (Adb @('shell','run-as','org.pal4.port','cat',"files/$Name")) -join "`n"}
function Wait-State([scriptblock]$Condition) {
    $deadline=[DateTime]::UtcNow.AddSeconds(30)
    while ([DateTime]::UtcNow -lt $deadline) {
        $data=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
        try {$state=($data -join "`n") | ConvertFrom-Json} catch {$state=$null}
        if ($state -and $state.fps -gt 0 -and (& $Condition $state)) {
            if ($state.gl_error -ne 0 -or -not $state.gpu_overlay_contract -or
                -not $state.gpu_depth_contract -or -not $state.gpu_composition_contract) {throw '图形状态检查失败'}
            return $state
        }
        Start-Sleep -Milliseconds 200
    }
    throw '未等到目标画面状态'
}
# 先核对安装包及源码记录，避免误用旧版程序。
& (Join-Path $PSScriptRoot 'verify-scripts.ps1') @options | Out-Null
if ($LASTEXITCODE -ne 0) {throw '脚本基线验证失败'}
& $dev run @options -Scene level_N01 -Animation new_game | Out-Null
if ($LASTEXITCODE -ne 0) {throw '新游戏启动失败'}
$waiting=Wait-State {param($s) $s.game_started -and $s.game_state -eq 'suspended' -and $s.game_last_service -eq 297 -and $s.game_calls -eq 3}
$nativeProcess=(Adb @('shell','pidof','org.pal4.port') -join '').Trim()
$frames=@((Read-App 'game-frames.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
if ($frames.Count -lt 3 -or $frames[0].state -ne 'suspended' -or $frames[0].calls -ne 1 -or $frames[0].fade_alpha -ne 0) {
    throw '首帧未在淡出命令处挂起'
}
$partial=@($frames | Where-Object {$_.fade_alpha -gt 0 -and $_.fade_alpha -lt 255})
if (-not $partial.Count) {throw '缺少实际GPU淡出中间帧'}
foreach ($frame in $partial) {
    if ($frame.calls -ne 1 -or $frame.last_service -ne 291 -or $frame.state -ne 'suspended') {throw '淡出未完成就恢复了脚本'}
    $alpha=[Math]::Floor($frame.fade_alpha)/255
    for ($axis=0;$axis -lt 3;$axis++) {
        $expected=$frame.before[$axis]*(1-$alpha)
        if ([Math]::Abs($frame.after[$axis]-$expected) -gt 2) {throw 'GPU像素与淡出透明度不符'}
    }
}
$last=@($frames | Where-Object {$_.fade_phase -eq 1 -and $_.calls -eq 2} | Select-Object -First 1)[0]
if ($last.fade_alpha -ne 255 -or $last.fade_phase -ne 1 -or $last.fade_elapsed -lt .099999 -or
    $last.calls -ne 2 -or $last.last_service -ne 237 -or $last.state -ne 'suspended' -or
    @($last.after | Where-Object {$_ -gt 1}).Count -or $waiting.game_story -ne 0) {throw '首个淡出结束状态不符'}
$actualCalls=@((Read-App 'runtime.log').Split("`n") | Where-Object {$_ -like 'game call *'} | ForEach-Object {$_.Substring(5).TrimEnd("`r")})
$originalCalls=@(Get-Content (Join-Path $OutputRoot 'assets\scripts\NewGame.trace') | Select-Object -First 3)
if (($actualCalls -join "`n") -cne ($originalCalls -join "`n")) {throw '实际新游戏调用不符原始入口记录'}
Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
$resumed=Wait-State {param($s) $s.context_generation -gt $waiting.context_generation -and $s.game_calls -eq 3 -and $s.fade_active -and $s.fade_alpha -eq 255}
& $dev scene @options -Scene level_N01 | Out-Null
if ($LASTEXITCODE -ne 0) {throw '返回预览失败'}
$restored=Wait-State {param($s) -not $s.game_started -and -not $s.fade_active -and $s.animation -eq 'C01'}
$media=@((Read-App 'media-events.jsonl').Split("`n") | Where-Object {$_} | ForEach-Object {$_ | ConvertFrom-Json})
if (-not @($media | Where-Object {$_.event -eq 'cancelled'}).Count) {throw '返回预览未取消原媒体所有者'}
if ($nativeProcess -ne (Adb @('shell','pidof','org.pal4.port') -join '').Trim()) {throw '验证期间进程发生变化'}
$report=@{device=$Device;process=$nativeProcess;verified_utc=[DateTime]::UtcNow.ToString('o');frames=$frames;
    waiting=$waiting;resumed=$resumed;restored=$restored;actual_calls=$actualCalls;media_events=$media;
    boundary='真实淡出后进入视频等待；本项取消视频并验证返回预览，完整播放见独立媒体报告';chapter_gameplay_validated=$false}
if (-not $ReportPath) {$ReportPath=Join-Path $OutputRoot 'emulator\screen-effect-verification.json'}
New-Item -ItemType Directory -Force (Split-Path $ReportPath -Parent) | Out-Null
$report | ConvertTo-Json -Depth 10 | Set-Content $ReportPath -Encoding utf8
"新游戏淡出、GPU像素与上下文恢复验证通过：$ReportPath"
