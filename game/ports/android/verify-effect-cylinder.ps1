[CmdletBinding()]
param(
    [string]$Device='emulator-5556',
    [string]$ToolRoot='H:/PAL4/Tools/android',
    [string]$OutputRoot='H:/PAL4/objs/pal4-android'
)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$adb=Join-Path $ToolRoot 'platform-tools/adb.exe'
$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
function Adb([string[]]$Arguments){$result=& $adb -s $Device @Arguments;if($LASTEXITCODE -ne 0){throw "ADB failed: $($Arguments[0])"};return $result}
function Status {
    $result=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
    if($LASTEXITCODE -ne 0){return $null}
    return ($result -join "`n") | ConvertFrom-Json
}
function Wait-State([scriptblock]$Predicate){
    $deadline=[DateTime]::UtcNow.AddSeconds(20)
    do{$value=Status;if($null -ne $value){if($value.gl_error -ne 0){throw 'GPU error'};if(& $Predicate $value){return $value}};Start-Sleep -Milliseconds 60}while([DateTime]::UtcNow -lt $deadline)
    throw "未到达预期圆柱状态：$Predicate；最后状态：$($value | ConvertTo-Json -Depth 8 -Compress)"
}
function Action([string]$Name){Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity','--es','action',$Name) | Out-Null}
function Capture([string]$Name){
    $remote="/data/local/tmp/pal4-cylinder-$Name.png";$local=Join-Path $OutputRoot "emulator/cylinder-$Name.png"
    Adb @('shell','screencap','-p',$remote) | Out-Null;Adb @('pull',$remote,$local) | Out-Null;return $local
}
$hostReport=Get-Content (Join-Path $OutputRoot 'prepared-data/H077-cylinder-owner-host.json') -Raw | ConvertFrom-Json
& (Join-Path $PSScriptRoot 'android-dev.ps1') run -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene effect_H077_cylinder | Out-Null
if($LASTEXITCODE -ne 0){throw '圆柱预览启动失败'}
$initial=Wait-State {param($s) $s.scene -ceq 'effect_H077_cylinder' -and $s.fps -gt 0 -and $s.effect_preview.visible -and $s.effect_preview_triangles -eq 16}
$process=(Adb @('shell','pidof','org.pal4.port') -join '').Trim()
$apkHash=(Get-FileHash (Join-Path $OutputRoot 'app/outputs/apk/debug/app-debug.apk')).Hash
$package=((Adb @('shell','pm','path','org.pal4.port') | Select-Object -First 1) -replace '^package:','').Trim()
$installed=((Adb @('shell','sha256sum',$package) -join '').Split(' ')[0]).ToUpperInvariant()
if($installed -cne $apkHash -or $initial.effect_preview_instances -ne 1 -or $initial.effect_preview_created -ne 1 -or
   $initial.effect_preview.texture -cne $hostReport.texture -or $initial.effect_preview.rgba_crc32 -ne $hostReport.rgba_crc32 -or
   ($initial.effect_preview.rgba -join ',') -cne '251,238,0,254' -or ($initial.effect_preview.matrix -join ',') -cne ($hostReport.matrix -join ',')){throw '原配置、纹理、模型或当前安装包不符主机'}
$visibleCapture=Capture 'visible'
Action hide
$hidden=Wait-State {param($s) -not $s.effect_preview.visible -and $s.effect_preview_triangles -eq 0}
$hiddenCapture=Capture 'hidden'
Action show
$shown=Wait-State {param($s) $s.effect_preview.visible -and $s.effect_preview_triangles -eq 16}
Action fade
$fading=Wait-State {param($s) $s.effect_preview.rgba[3] -gt 20 -and $s.effect_preview.rgba[3] -lt 230}
Adb @('shell','input','keyevent','KEYCODE_HOME') | Out-Null
Start-Sleep -Milliseconds 300;$paused=Status
Start-Sleep -Milliseconds 600;$still=Status
if(($paused.effect_preview | ConvertTo-Json -Depth 8 -Compress) -cne ($still.effect_preview | ConvertTo-Json -Depth 8 -Compress)){throw '后台圆柱状态仍在推进'}
Adb @('shell','am','start','-W','--activity-single-top','-n','org.pal4.port/.MainActivity') | Out-Null
$resumed=Wait-State {param($s) $s.context_generation -gt $paused.context_generation -and $s.fps -gt 0}
if($resumed.effect_preview_created -ne 1 -or $resumed.effect_preview_instances -ne 1 -or $resumed.effect_preview.rgba[3] -gt $paused.effect_preview.rgba[3] -or
   $resumed.effect_preview.rgba_crc32 -ne $initial.effect_preview.rgba_crc32 -or (Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw 'EGL重建丢失或重建了CPU圆柱/纹理/淡出状态'}
$faded=Wait-State {param($s) $s.effect_preview.rgba[3] -eq 0}
$fadedCapture=Capture 'faded'
Action reset
$reset=Wait-State {param($s) $s.effect_preview.rgba[3] -eq 254}
Start-Sleep -Milliseconds 300;$reset=Status
if(($reset.effect_preview.rgba -join ',') -cne '251,238,0,254' -or ($reset.effect_preview.matrix -join ',') -cne ($initial.effect_preview.matrix -join ',')){throw '复位未恢复原配置或没有清除淡出'}
$resetCapture=Capture 'reset'
$pixelPath=Join-Path $OutputRoot 'emulator/cylinder-pixel-verification.json'
& python (Join-Path $PSScriptRoot '../tools/verify_effect_cylinder_pixels.py') $visibleCapture $hiddenCapture $fadedCapture $resetCapture $pixelPath
if($LASTEXITCODE -ne 0){throw '原圆柱像素核对失败'}
& (Join-Path $PSScriptRoot 'android-dev.ps1') scene -Device $Device -ToolRoot $ToolRoot -OutputRoot $OutputRoot -Scene Q01 | Out-Null
$left=Wait-State {param($s) $s.scene -ceq 'Q01' -and $s.effect_preview_instances -eq 0 -and $s.fps -gt 0}
if((Adb @('shell','pidof','org.pal4.port') -join '').Trim() -cne $process){throw '离开预览重启了进程'}
$report=@{apk_sha256=$apkHash;process=$process;initial=$initial;hidden=$hidden;shown=$shown;fading=$fading;paused=$paused;resumed=$resumed;faded=$faded;reset=$reset;left=$left;pixels=(Get-Content $pixelPath -Raw | ConvertFrom-Json);chapter_gameplay_validated=$false}
$report | ConvertTo-Json -Depth 14 | Set-Content (Join-Path $OutputRoot 'emulator/cylinder-verification.json') -Encoding utf8
'原EFT圆柱、DDS纹理、显隐/淡出/复位、后台与EGL保持及离开释放通过'
