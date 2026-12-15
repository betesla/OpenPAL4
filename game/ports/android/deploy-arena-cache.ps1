[CmdletBinding()]
param(
    [string]$Device='',
    [string]$ToolRoot='H:\PAL4\Tools\android',
    [string]$OutputRoot='H:\PAL4\objs\pal4-android',
    [Parameter(Mandatory)][string]$PreparedRoot,
    [Parameter(Mandatory)][string]$SourceVerification,
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$World='Q01',
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$Scene='Q01'
)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$adb=Join-Path $ToolRoot 'platform-tools/adb.exe'
$Device=Resolve-Pal4AdbDevice -Adb $adb -Preferred $Device
function Adb([string[]]$Arguments){$result=& $adb -s $Device @Arguments;if($LASTEXITCODE -ne 0){throw 'ADB缓存部署失败'};return $result}
$World=$World.ToUpperInvariant();$Scene=$Scene.ToUpperInvariant()
$source=Join-Path $PreparedRoot "arena/$World/$Scene"
$manifestPath=Join-Path $source 'manifest.json'
$manifest=Get-Content $manifestPath -Raw | ConvertFrom-Json
$proof=Get-Content $SourceVerification -Raw | ConvertFrom-Json
if(-not $proof.passed -or $proof.manifest_sha256 -cne (Get-FileHash $manifestPath).Hash.ToLowerInvariant()){throw '缓存缺少匹配的原CPK输入核验'}
if($manifest.world -cne $World -or $manifest.scene -cne $Scene){throw '缓存清单场景不符'}
$cacheBase='/sdcard/Android/data/org.pal4.port/files/PAL4/cache'
$destination="$cacheBase/arena/$World/$Scene"
Adb @('shell','mkdir','-p',$destination) | Out-Null
# ADB创建的Android目录默认可能是0770；应用需要读取/穿越缓存目录。
foreach($directory in @($cacheBase,"$cacheBase/arena","$cacheBase/arena/$World",$destination)){
    Adb @('shell','chmod','755',$directory) | Out-Null
}
# 完整几何先核验，能力描述最后部署。
$files=@(Get-ChildItem -LiteralPath $source -File -Recurse | Where-Object {$_.Extension -in @('.p4d','.p4s','.p4c','.p4a','.p4g')} | Sort-Object @{Expression={$_.Name -ceq 'arena.p4d'}},FullName)
if(-not $files.Count -or $manifest.cache_members.Count -ne $files.Count){throw '缓存文件与清单数量不符'}
$records=@()
foreach($file in $files){
    $relative=[IO.Path]::GetRelativePath($source,$file.FullName).Replace('\','/')
    $hash=(Get-FileHash -LiteralPath $file.FullName).Hash.ToLowerInvariant()
    $expected=@($manifest.cache_members | Where-Object {$_.member -ceq $relative})
    if($expected.Count -ne 1 -or $expected[0].sha256 -cne $hash -or $expected[0].bytes -ne $file.Length){throw "源缓存不符准备清单：$relative"}
    $target="$destination/$relative"
    $parent=$target -replace '/[^/]+$',''
    Adb @('shell','mkdir','-p',$parent) | Out-Null
    Adb @('shell','chmod','755',$parent) | Out-Null
    Adb @('push',$file.FullName,$target) | Out-Null
    Adb @('shell','chmod','644',$target) | Out-Null
    $actual=((Adb @('shell','sha256sum',$target) -join '').Split(' ')[0]).ToLowerInvariant()
    if($actual -cne $hash){throw "设备缓存哈希不符：$relative"}
    $records+=@{member="arena/$World/$Scene/$relative";sha256=$hash;bytes=$file.Length}
}
$report=@{prepared_root=[IO.Path]::GetFullPath($PreparedRoot);source_verification_sha256=(Get-FileHash $SourceVerification).Hash.ToLowerInvariant();device=$Device;world=$World;scene=$Scene;destination=$destination;verified_utc=[DateTime]::UtcNow.ToString('o');members=$records;original_records_copied=$false;cache_invalidation_implemented=$false}
$reportDirectory=Join-Path $OutputRoot 'emulator'
New-Item -ItemType Directory -Force $reportDirectory | Out-Null
$reportPath=Join-Path $reportDirectory "arena-cache-$World-$Scene.json"
$report | ConvertTo-Json -Depth 5 | Set-Content $reportPath -Encoding utf8
"用户缓存已部署并逐文件核对：$reportPath"
