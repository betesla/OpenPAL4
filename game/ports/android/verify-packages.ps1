[CmdletBinding()]
param(
    [string]$Device='emulator-5556',
    [string]$ToolRoot='H:\PAL4\Tools\android',
    [string]$OutputRoot='H:\PAL4\objs\pal4-android',
    [string]$GameData='H:\PAL4\Games\PAL4_original_steam\gamedata'
)
$ErrorActionPreference='Stop'
$adb=Join-Path $ToolRoot 'platform-tools\adb.exe'
$hostProbe=Join-Path $OutputRoot 'host-tests-msvc\Debug\pal4_portable_package_tests.exe'
$androidProbe=Join-Path $OutputRoot 'package-android-x86_64\pal4_portable_package_tests'
$oracle=Join-Path $OutputRoot 'script-oracle\Release\pal4_script_oracle.exe'
$destination=Join-Path $OutputRoot 'emulator\packages'
$remote='/data/local/tmp/pal4-package-probe'
New-Item -ItemType Directory -Force $destination | Out-Null
function Invoke-Adb([string[]]$Arguments) {
    $result=& $adb -s $Device @Arguments
    if($LASTEXITCODE -ne 0){throw "ADB操作失败：$($Arguments[0])"}
    return $result
}
function Invoke-Probe([string[]]$Arguments) {
    $result=& $hostProbe @Arguments
    if($LASTEXITCODE -ne 0){throw '主机原包读取失败'}
    return ($result -join "`n")
}
Invoke-Adb @('shell','mkdir','-p',$remote) | Out-Null
Invoke-Adb @('push',$androidProbe,"$remote/reader") | Out-Null
Invoke-Adb @('shell','chmod','700',"$remote/reader") | Out-Null
$contracts=Invoke-Adb @('shell',"$remote/reader")
$archives=@{}
foreach($name in @('script.cpk','Music/p23.smp')) {
    $source=Join-Path $GameData $name
    $leaf=[IO.Path]::GetFileName($name)
    Invoke-Adb @('push',$source,"$remote/$leaf") | Out-Null
    $hash=(Get-FileHash $source -Algorithm SHA256).Hash.ToLowerInvariant()
    $deviceHash=((Invoke-Adb @('shell','sha256sum',"$remote/$leaf")) -join ' ').Split(' ')[0]
    if($hash -cne $deviceHash){throw '原始包传输校验失败'}
    $archives[$leaf]=@{source=$source;sha256=$hash}
}
$members=@()
foreach($name in @('script.csb','Q01.csb','M01.csb','Music.csb','p23.mp3')) {
    $archive=if($name.EndsWith('.mp3')){'p23.smp'}else{'script.cpk'}
    $source=$archives[$archive].source
    $hostOutput=Join-Path $destination "host-$name"
    $deviceOutput=Join-Path $destination "android-$name"
    $hostResult=Invoke-Probe @($source,$name,$hostOutput)
    $deviceResult=Invoke-Adb @('shell',"$remote/reader","$remote/$archive",$name,"$remote/$name")
    Invoke-Adb @('pull',"$remote/$name",$deviceOutput) | Out-Null
    $hash=(Get-FileHash $hostOutput -Algorithm SHA256).Hash
    if($hash -cne (Get-FileHash $deviceOutput -Algorithm SHA256).Hash){throw "成员字节不一致：$name"}
    $bytes=[IO.File]::ReadAllBytes($deviceOutput)
    if($name.EndsWith('.csb') -and ([BitConverter]::ToUInt32($bytes,0)+4 -ne $bytes.Length)) {throw "CSB外层长度不符：$name"}
    $members+=@{name=$name;archive=$archive;bytes=$bytes.Length;sha256=$hash;host=$hostResult;android=($deviceResult -join "`n")}
}
$trace=& $oracle (Join-Path $destination 'android-script.csb') --record NewGame 0
if($LASTEXITCODE -ne 0){throw '原包NewGame旧引擎执行失败'}
$calls=@($trace | Where-Object {$_ -match '^call '})
if($calls.Count -ne 8 -or $trace[-1] -ne 'final 10100'){throw 'NewGame调用数或最终剧情值不符'}
$trace | Set-Content (Join-Path $destination 'original-newgame.trace') -Encoding utf8
$report=@{verified_utc=[DateTime]::UtcNow.ToString('o');device=$Device;archives=$archives;members=$members;
    reader_sha256=(Get-FileHash $androidProbe -Algorithm SHA256).Hash;contracts=$contracts;
    original_newgame_trace=$trace;windows_x86_csb_execution=$true;android_csb_execution=$false;
    chapter_gameplay_validated=$false}
$report | ConvertTo-Json -Depth 8 | Set-Content (Join-Path $destination 'verification.json') -Encoding utf8
'原始CPK/SMP安卓读取通过；旧CSB安卓执行仍未实现。'
