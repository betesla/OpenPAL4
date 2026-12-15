[CmdletBinding()]
param(
    [string]$ToolRoot='H:\PAL4\Tools\android',
    [string]$OutputRoot='H:\PAL4\objs\pal4-android',
    [string]$Device='',
    [ValidateSet('101','103','105','106')][string]$Actor='101',
    [ValidatePattern('^[A-Za-z0-9_]+$')][string]$SecondClip='Z02',
    [string]$ReportPath=''
)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$adb=Join-Path $ToolRoot 'platform-tools\adb.exe'
if (-not (Test-Path $adb)) { $adb=Join-Path $ToolRoot 'sdk\platform-tools\adb.exe' }
$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
$dev=Join-Path $PSScriptRoot 'android-dev.ps1'
$options=@{ ToolRoot=$ToolRoot; OutputRoot=$OutputRoot; Device=$Device }
$sceneName="actor_$Actor"
$asset=Join-Path $OutputRoot "assets\actors\actor_$Actor.p4a"
$manifest=Get-Content ([IO.Path]::ChangeExtension($asset,'.json')) -Raw | ConvertFrom-Json
if ((Get-FileHash $asset -Algorithm SHA256).Hash -ine $manifest.package_sha256) {throw '角色资源哈希不符'}
if ('Z01' -notin $manifest.clips.name -or $SecondClip -notin $manifest.clips.name -or $SecondClip -eq 'Z01') {throw '需要两个已有且不同的动作'}
$expectedFrames=$manifest.frames
$expectedTriangles=$manifest.triangles
$apk=Join-Path $OutputRoot 'app\outputs\apk\debug\app-debug.apk'
$apkHash=(Get-FileHash $apk -Algorithm SHA256).Hash
$packagePaths=@(& $adb -s $Device shell pm path org.pal4.port)
if ($LASTEXITCODE -ne 0 -or -not $packagePaths.Count) {throw '无法读取安装包路径'}
$packagePath=($packagePaths[0] -replace '^package:','').Trim()
if ($LASTEXITCODE -ne 0 -or -not $packagePath.EndsWith('/base.apk')) {throw '无法定位安装包'}
$installedHash=((& $adb -s $Device shell sha256sum $packagePath) -join ' ').Split(' ')[0]
if ($LASTEXITCODE -ne 0 -or $installedHash -ine $apkHash) {throw '请先部署当前APK'}
$samples=[Collections.Generic.List[object]]::new()
function Wait-Actor([string]$Clip,[double]$After=-1,[int]$MinimumContext=1) {
    $deadline=[DateTime]::UtcNow.AddSeconds(30)
    while ([DateTime]::UtcNow -lt $deadline) {
        $data=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
        if ($LASTEXITCODE -eq 0 -and $data) {
            try { $status=($data -join "`n") | ConvertFrom-Json } catch { $status=$null }
            if ($status -and $status.scene -eq $sceneName -and $status.animation -eq $Clip -and
                $status.animation_seconds -gt $After -and $status.context_generation -ge $MinimumContext) {
                if ($status.gl_error -ne 0 -or $status.actor_frames -ne $expectedFrames -or $status.triangles -ne $expectedTriangles -or
                    -not $status.gpu_depth_contract -or $status.fps -le 0) { throw 'Unhealthy actor render status' }
                $samples.Add($status); return $status
            }
        }
        Start-Sleep -Milliseconds 250
    }
    throw "No healthy $sceneName/$Clip status within 30 seconds"
}
& $dev run @options -Scene $sceneName -Animation Z01 | Out-Null
$first=Wait-Actor Z01
$processId=(& $adb -s $Device shell pidof org.pal4.port).Trim()
$second=Wait-Actor Z01 ($first.animation_seconds+.5)
if ([math]::Abs($first.pose_checksum-$second.pose_checksum) -lt .0001) { throw 'Z01 pose did not change over time' }
& $dev scene @options -Scene $sceneName -Animation $SecondClip | Out-Null
$third=Wait-Actor $SecondClip
$fourth=Wait-Actor $SecondClip ($third.animation_seconds+.5)
if ([math]::Abs($third.pose_checksum-$fourth.pose_checksum) -lt .0001) { throw "$SecondClip pose did not change over time" }
if ((& $adb -s $Device shell pidof org.pal4.port).Trim() -ne $processId) { throw 'Animation switch restarted native process' }
& $adb -s $Device shell input keyevent KEYCODE_HOME | Out-Null
Start-Sleep -Seconds 1
& $adb -s $Device shell am start -W --activity-single-top -n org.pal4.port/.MainActivity | Out-Null
$null=Wait-Actor $SecondClip -MinimumContext ($fourth.context_generation+1)
& $dev scene @options -Scene Q01 | Out-Null
# The world renderer shares the same dynamic buffer backend; require its normal
# static-scene status before returning to the actor in this process.
$deadline=[DateTime]::UtcNow.AddSeconds(30); $world=$null
while ([DateTime]::UtcNow -lt $deadline) {
    $text=& $adb -s $Device shell run-as org.pal4.port cat files/status.json 2>$null
    try { $world=($text -join "`n") | ConvertFrom-Json } catch { $world=$null }
    if ($world -and $world.scene -eq 'Q01' -and $world.gl_error -eq 0 -and $world.actor_frames -eq 0) { break }
    $world=$null; Start-Sleep -Milliseconds 250
}
if (-not $world) { throw 'Could not return from animated actor to world graphics' }
& $dev scene @options -Scene $sceneName | Out-Null
$null=Wait-Actor Z01
if ((& $adb -s $Device shell pidof org.pal4.port).Trim() -ne $processId) { throw 'Actor lifecycle verification restarted native process' }
if (-not $ReportPath) { $ReportPath=Join-Path $OutputRoot 'actor-verification.json' }
@{ device=$Device; actor=$Actor; verified_utc=[DateTime]::UtcNow.ToString('o'); process=$processId;
    apk_sha256=$apkHash;actor_package_sha256=$manifest.package_sha256;second_clip=$SecondClip;
    samples=$samples.ToArray(); world_return=$world; source_deformation_parity_verified=$false;
    chapter_gameplay_validated=$false } | ConvertTo-Json -Depth 6 | Set-Content $ReportPath -Encoding utf8
"Actor animation/lifecycle verification passed: $ReportPath"
