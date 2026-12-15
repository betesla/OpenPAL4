[CmdletBinding()]
param([string]$OutputRoot='H:/PAL4/objs/pal4-switch-test',[switch]$DataOnly)
$ErrorActionPreference='Stop'
$mtpShell=New-Object -ComObject Shell.Application
$mtpDevice=@($mtpShell.Namespace(17).Items()) | Where-Object Name -eq 'Switch'
if(-not $mtpDevice){throw '没有识别到DBI MTP的Switch设备'}
$mtpSd=@($mtpDevice.GetFolder.Items()) | Where-Object Name -eq '1: SD Card'
if(-not $mtpSd){throw '未找到DBI的SD Card'}
$mtpSwitch=@($mtpSd.GetFolder.Items()) | Where-Object Name -eq 'switch'
if(-not $mtpSwitch){throw 'SD卡上缺少switch目录'}
function Folder([object]$Parent,[string]$Name){$child=@($Parent.GetFolder.Items()) | Where-Object Name -eq $Name;if(-not $child){$Parent.GetFolder.NewFolder($Name);$child=@($Parent.GetFolder.Items()) | Where-Object Name -eq $Name};if(-not $child){throw "MTP目录创建失败：$Name"};return $child}
$target=Folder $mtpSwitch 'pal4-test'
$stage=Join-Path $OutputRoot 'stage/pal4-test'
$paths=if($DataOnly){@((Get-Content (Join-Path $stage 'local-data-manifest.json') -Raw | ConvertFrom-Json).files.member)+@('local-data-manifest.json')}else{@('pal4_test.nro','README.txt')}
$verified=[System.Collections.Generic.List[object]]::new()
foreach($relative in $paths){
    $source=Join-Path $stage $relative;$info=Get-Item -LiteralPath $source;$parts=$relative -split '/';$destination=$target
    for($index=0;$index -lt $parts.Length-1;$index++){$destination=Folder $destination $parts[$index]}
    $existing=@($destination.GetFolder.Items()) | Where-Object Name -eq $info.Name
    if(-not $existing -or [long]$existing.ExtendedProperty('System.Size') -ne $info.Length -or -not $DataOnly){$destination.GetFolder.CopyHere($info.FullName,1556)}
    $deadline=[DateTime]::UtcNow.AddSeconds(120);$stable=0
    do{$item=@($destination.GetFolder.Items()) | Where-Object Name -eq $info.Name;if($item -and [long]$item.ExtendedProperty('System.Size') -eq $info.Length){$stable++}else{$stable=0};if($stable -ge 2){break};Start-Sleep -Milliseconds 500}while([DateTime]::UtcNow -lt $deadline)
    if($stable -lt 2){throw "MTP文件复制未完成：$relative"}
    $verified.Add(@{member=$relative;bytes=$info.Length});"MTP $($verified.Count)/$($paths.Count): $relative ($($info.Length) bytes)"
}
if(-not $DataOnly){
    $readback=Join-Path $OutputRoot ('mtp-readback-'+[guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $readback | Out-Null
    $nro=@($target.GetFolder.Items()) | Where-Object Name -eq 'pal4_test.nro'
    $mtpShell.Namespace($readback).CopyHere($nro,1556)
    $localNro=Join-Path $stage 'pal4_test.nro';$returnedNro=Join-Path $readback 'pal4_test.nro'
    $deadline=[DateTime]::UtcNow.AddSeconds(120);$expected=(Get-FileHash $localNro -Algorithm SHA256).Hash;$actual=''
    do {
        if(Test-Path -LiteralPath $returnedNro){
            try {$actual=(Get-FileHash $returnedNro -Algorithm SHA256).Hash}catch {$actual=''}
            if($actual -eq $expected){break}
        }
        Start-Sleep -Milliseconds 500
    }while([DateTime]::UtcNow -lt $deadline)
    if($actual -ne $expected){throw 'MTP NRO读回SHA256不符'}
    $verified.Add(@{member='pal4_test.nro';readback_sha256=$actual;readback=$returnedNro})
    "MTP NRO读回SHA256通过：$actual"
}
$record=if($DataOnly){'mtp-data-verification.json'}else{'mtp-runtime-verification.json'}
@{device='Switch';storage='1: SD Card';destination='switch/pal4-test';files=$verified;verified_utc=[DateTime]::UtcNow.ToString('o')} | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $OutputRoot $record) -Encoding utf8
if($DataOnly){'MTP资源文件尺寸核对通过。'}else{'MTP运行时尺寸及NRO读回SHA256核对通过。'}
