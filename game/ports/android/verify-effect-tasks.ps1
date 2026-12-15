[CmdletBinding()]
param([string]$Device='emulator-5556',[string]$ToolRoot='H:/PAL4/Tools/android',[string]$OutputRoot='H:/PAL4/objs/pal4-android')
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$adb=Join-Path $ToolRoot 'platform-tools/adb.exe'
$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
function Adb([string[]]$Arguments){$result=& $adb -s $Device @Arguments;if($LASTEXITCODE){throw "ADB failed: $($Arguments[0])"};return $result}
function Status {
    $data=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
    if($LASTEXITCODE){return $null};return ($data -join "`n") | ConvertFrom-Json
}
function Wait-State([scriptblock]$Predicate){
    $deadline=[DateTime]::UtcNow.AddSeconds(20)
    do{$s=Status;if($s){if($s.gl_error -ne 0){throw 'GPU error'};if(& $Predicate $s){return $s}};Start-Sleep -Milliseconds 30}while([DateTime]::UtcNow -lt $deadline)
    throw "任务状态超时：$Predicate；$($s | ConvertTo-Json -Depth 8 -Compress)"
}
& (Join-Path $PSScriptRoot 'android-dev.ps1') run -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene effect_H077_cylinder | Out-Null
$initial=Wait-State {param($s) $s.scene -ceq 'effect_H077_cylinder' -and $s.fps -gt 0}
$process=(Adb @('shell','pidof','org.pal4.port') -join '').Trim()
$hash=(Get-FileHash (Join-Path $OutputRoot 'app/outputs/apk/debug/app-debug.apk')).Hash
$package=((Adb @('shell','pm','path','org.pal4.port') | Select-Object -First 1) -replace '^package:','').Trim()
if(((Adb @('shell','sha256sum',$package) -join '').Split(' ')[0]).ToUpperInvariant() -cne $hash){throw '安装包不符'}
Adb @('shell','am','start','--activity-single-top','-n','org.pal4.port/.MainActivity','--es','action','tasks') | Out-Null
$running=Wait-State {param($s) $s.effect_tasks -and $s.effect_tasks.frames -gt 0 -and -not $s.effect_tasks.finished}
Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
Start-Sleep -Milliseconds 250;$paused=Status
Start-Sleep -Milliseconds 650;$still=Status
if(-not $paused.effect_tasks -or $paused.effect_tasks.finished){throw '未捕获任务运行中的后台暂停'}
if(($paused.effect_tasks | ConvertTo-Json -Depth 8 -Compress) -cne ($still.effect_tasks | ConvertTo-Json -Depth 8 -Compress)){throw '后台任务仍在推进'}
Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
$final=Wait-State {param($s) $s.effect_tasks.finished -and $s.effect_tasks.deleted -eq 4}
if($final.context_generation -le $initial.context_generation -or $final.effect_preview_created -ne 1 -or
   $final.effect_preview_instances -ne 1 -or $final.effect_preview.visible -or $final.effect_preview.rgba[3] -ne 0 -or
   (Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw 'EGL保持、任务自然结束或同进程验证失败'}
$trace=Join-Path $OutputRoot 'emulator/effect-task-frames.jsonl'
$data=Adb @('shell','run-as','org.pal4.port','cat','files/effect-task-frames.jsonl')
($data -join "`n") | Set-Content $trace -Encoding utf8
$numeric=Join-Path $OutputRoot 'emulator/effect-task-numeric-verification.json'
& python (Join-Path $PSScriptRoot '../tools/verify_effect_tasks.py') (Join-Path $OutputRoot 'prepared-data/effect-original-documents/Q01/H_077.json') $trace $numeric
if($LASTEXITCODE){throw '原参数逐帧核对失败'}
Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity','--es','action','reset') | Out-Null
$reset=Wait-State {param($s) $s.effect_preview.rgba[3] -eq 254}
& (Join-Path $PSScriptRoot 'android-dev.ps1') scene -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene Q01 | Out-Null
$left=Wait-State {param($s) $s.scene -ceq 'Q01' -and $s.effect_preview_instances -eq 0 -and $s.fps -gt 0}
if((Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw '离开任务预览重启了进程'}
@{apk_sha256=$hash;process=$process;initial=$initial;paused=$paused;still=$still;final=$final;reset=$reset;left=$left;
  numeric=(Get-Content $numeric -Raw | ConvertFrom-Json);chapter_gameplay_validated=$false} | ConvertTo-Json -Depth 14 | Set-Content (Join-Path $OutputRoot 'emulator/effect-task-verification.json') -Encoding utf8
'原圆柱任务时序/缩放/alpha/隐藏、后台冻结与EGL保持、结束和切场释放通过'
