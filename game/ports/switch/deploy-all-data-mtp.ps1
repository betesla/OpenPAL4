[CmdletBinding()]
param(
    [string]$GameData='H:/PAL4/Games/PAL4_original_steam/gamedata',
    [string]$OutputRoot='H:/PAL4/objs/pal4-switch-test',
    [string]$SoundArchive,
    [switch]$LooseSound
)
$ErrorActionPreference='Stop'
$source=(Get-Item -LiteralPath $GameData).FullName
if((Split-Path $source -Leaf) -ine 'gamedata'){throw '源目录必须是原gamedata'}
if($SoundArchive -and $LooseSound){throw 'SoundArchive 和 LooseSound 不能同时使用'}
if($LooseSound -and -not (Test-Path -LiteralPath (Join-Path $source 'PALSound') -PathType Container)){
    throw '兼容模式需要原 PALSound 目录'
}
if(-not $SoundArchive -and -not $LooseSound){
    $SoundArchive=Join-Path $source 'PALSound.cpk'
    if(-not (Test-Path -LiteralPath $SoundArchive -PathType Leaf)){$SoundArchive=$null}
}
$archive=$null
if($SoundArchive){
    $archive=Get-Item -LiteralPath $SoundArchive
    if($archive.PSIsContainer -or $archive.Name -ine 'PALSound.cpk' -or
       ($archive.Attributes -band [IO.FileAttributes]::ReparsePoint)){throw '请提供普通文件 PALSound.cpk'}
}
$selected=@(Get-ChildItem -LiteralPath $source | Where-Object {
    -not (($archive -or $LooseSound) -and $_.Name -ieq 'PALSound.cpk') -and
    -not ($archive -and $_.PSIsContainer -and $_.Name -ieq 'PALSound')
})
$recordRoot=Join-Path $OutputRoot 'full-user-data-mtp';New-Item -ItemType Directory -Force $recordRoot | Out-Null
$mtpShell=New-Object -ComObject Shell.Application
$device=@($mtpShell.Namespace(17).Items()) | Where-Object Name -eq 'Switch'
if(-not $device){throw '没有识别到DBI MTP Switch'}
$storage=@($device.GetFolder.Items()) | Where-Object Name -eq '1: SD Card'
if(-not $storage){throw '没有识别到DBI SD Card'}
function Child([object]$Parent,[string]$Name){
    $item=@($Parent.GetFolder.Items()) | Where-Object Name -eq $Name
    if(-not $item){$Parent.GetFolder.NewFolder($Name);$item=@($Parent.GetFolder.Items()) | Where-Object Name -eq $Name}
    if(-not $item){throw "MTP目录不可用：$Name"};return $item
}
$target=Child (Child (Child $storage 'switch') 'pal4-test') 'PAL4'
$expected=[System.Collections.Generic.Dictionary[string,long]]::new([StringComparer]::OrdinalIgnoreCase)
foreach($entry in $selected){
    $files=if($entry.PSIsContainer){Get-ChildItem -LiteralPath $entry.FullName -File -Recurse}else{$entry}
    foreach($file in $files){
        $relative=[IO.Path]::GetRelativePath($source,$file.FullName).Replace('\','/')
        $expected.Add($relative,$file.Length)
    }
}
if($archive){$expected.Add($archive.Name,$archive.Length)}
$totalBytes=($expected.Values | Measure-Object -Sum).Sum
$state=[ordered]@{source=$source;destination='switch/pal4-test/PAL4/gamedata';total_files=$expected.Count;total_bytes=$totalBytes;matched_files=0;matched_bytes=0;complete=$false;status='copying';started_utc=[DateTime]::UtcNow.ToString('o')}
$state.sound_mode=if($archive){'archive'}else{'loose'}
if($archive){$state.sound_archive_source=$archive.FullName}
function Save-Progress {$state.updated_utc=[DateTime]::UtcNow.ToString('o');$state | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $recordRoot 'progress.json') -Encoding utf8}
Save-Progress
"MTP开始复制游戏资源：$($expected.Count)文件，$([Math]::Round($totalBytes/1GB,3)) GiB"
if($archive -or $LooseSound){
    # Shell continues to own the recursive copy for each selected top-level
    # item. Leave any existing files in the excluded PALSound folder alone.
    $gamedata=Child $target 'gamedata'
    foreach($entry in $selected){$gamedata.GetFolder.CopyHere($entry.FullName,1556)}
    if($archive){$gamedata.GetFolder.CopyHere($archive.FullName,1556)}
}else{
    $target.GetFolder.CopyHere($source,1556)
}
$deadline=[DateTime]::UtcNow.AddMinutes(120);$stable=0;$lastMatched=-1
while([DateTime]::UtcNow -lt $deadline){
    $root=@($target.GetFolder.Items()) | Where-Object Name -eq 'gamedata'
    if(-not $root){Start-Sleep -Seconds 3;continue}
    $actual=[System.Collections.Generic.Dictionary[string,long]]::new([StringComparer]::OrdinalIgnoreCase)
    $pending=[System.Collections.Generic.Queue[object]]::new();$pending.Enqueue(@{folder=$root;prefix=''})
    while($pending.Count){
        $node=$pending.Dequeue()
        foreach($item in @($node.folder.GetFolder.Items())){
            $relative=$node.prefix+$item.Name
            if($archive -and $relative -ieq 'PALSound' -and $item.IsFolder){continue}
            if($item.IsFolder){$pending.Enqueue(@{folder=$item;prefix=$relative+'/'})}
            else{$actual[$relative]=[long]$item.ExtendedProperty('System.Size')}
        }
    }
    $matched=0;$matchedBytes=0L;$missing=[System.Collections.Generic.List[string]]::new()
    foreach($entry in $expected.GetEnumerator()){
        if($actual.ContainsKey($entry.Key) -and $actual[$entry.Key] -eq $entry.Value){$matched++;$matchedBytes+=$entry.Value}else{$missing.Add($entry.Key)}
    }
    $state.matched_files=$matched;$state.matched_bytes=$matchedBytes;Save-Progress
    if($matched -ne $lastMatched){"MTP尺寸核对：$matched/$($expected.Count)，$([Math]::Round($matchedBytes/1GB,3)) GiB";$lastMatched=$matched}
    if($matched -eq $expected.Count){$stable++}else{$stable=0}
    if($stable -ge 2){break}
    Start-Sleep -Seconds 5
}
if($stable -lt 2){$state.status='incomplete';Save-Progress;throw "MTP整树未全部完成，缺少/尺寸不符$($missing.Count)个文件"}
$readback=Join-Path $recordRoot 'readback';New-Item -ItemType Directory -Force $readback | Out-Null
$hashes=[System.Collections.Generic.List[object]]::new()
$soundSample=if($archive){$archive.Name}else{'PALSound/WJ025.wav'}
foreach($relative in @('script.cpk','SceneData.cpk','PALActor.cpk','PALObject.cpk','ui.cpk','Effect.cpk','videoa.cpk',$soundSample,'PALWorld/q04.cpk')){
    $parts=$relative -split '/';$folder=@($target.GetFolder.Items()) | Where-Object Name -eq 'gamedata'
    for($i=0;$i -lt $parts.Length-1;$i++){$folder=@($folder.GetFolder.Items()) | Where-Object Name -eq $parts[$i]}
    $item=@($folder.GetFolder.Items()) | Where-Object Name -eq $parts[-1]
    if(-not $item){throw "MTP抽样文件不存在：$relative"}
    $localDirectory=Join-Path $readback ([IO.Path]::GetDirectoryName($relative));New-Item -ItemType Directory -Force $localDirectory | Out-Null
    $returned=Join-Path $readback $relative;$local=Join-Path $source $relative
    if($archive -and $relative -ieq $archive.Name){$local=$archive.FullName}
    if(Test-Path -LiteralPath $returned){Remove-Item -LiteralPath $returned}
    $mtpShell.Namespace($localDirectory).CopyHere($item,1556)
    $limit=[DateTime]::UtcNow.AddMinutes($(if($archive -and $relative -ieq $archive.Name){30}else{4}))
    $expectedHash=(Get-FileHash -LiteralPath $local).Hash;$returnedHash=''
    do{
        if(Test-Path -LiteralPath $returned){try{if((Get-Item -LiteralPath $returned).Length -eq (Get-Item -LiteralPath $local).Length){$returnedHash=(Get-FileHash -LiteralPath $returned).Hash}}catch{$returnedHash=''}}
        if($returnedHash -eq $expectedHash){break};Start-Sleep -Milliseconds 500
    }while([DateTime]::UtcNow -lt $limit)
    if($returnedHash -ne $expectedHash){$state.status='readback_failed';Save-Progress;throw "MTP读回SHA256不符：$relative"}
    $hashes.Add(@{member=$relative;sha256=$returnedHash});"MTP读回SHA256通过：$relative"
}
$state.status='complete';$state.complete=$true;Save-Progress
@{source=$source;destination=$state.destination;sound_mode=$state.sound_mode;contains_user_assets=$true;all_file_sizes_verified=$true;all_file_hashes_verified=$false;files=@($expected.GetEnumerator() | ForEach-Object {@{member=$_.Key;bytes=$_.Value}});hash_samples=$hashes;completed_utc=[DateTime]::UtcNow.ToString('o')} | ConvertTo-Json -Depth 6 | Set-Content (Join-Path $recordRoot 'verification.json') -Encoding utf8
'MTP游戏资源复制及逐文件尺寸核对完成；关键资源读回SHA256通过。'
