[CmdletBinding()]
param([string]$GameData='H:/PAL4/Games/PAL4_original_steam/gamedata',[string]$AndroidOutput='H:/PAL4/objs/pal4-android',[string]$OutputRoot='H:/PAL4/objs/pal4-switch-test')
$ErrorActionPreference='Stop'
$stage=Join-Path $OutputRoot 'stage/pal4-test';New-Item -ItemType Directory -Force $stage | Out-Null
$records=[System.Collections.Generic.List[object]]::new()
function Copy-Input([string]$Source,[string]$Relative,[string]$Kind){$destination=Join-Path $stage $Relative;New-Item -ItemType Directory -Force (Split-Path $destination -Parent) | Out-Null;Copy-Item -LiteralPath $Source -Destination $destination -Force;$sourceHash=(Get-FileHash -LiteralPath $Source).Hash;if((Get-FileHash -LiteralPath $destination).Hash -cne $sourceHash){throw "本地复制校验失败：$Relative"};$records.Add(@{member=$Relative;bytes=(Get-Item -LiteralPath $Source).Length;sha256=$sourceHash;kind=$Kind})}
foreach($name in @('script.cpk','scenedata.cpk','palactor.cpk','palobject.cpk','ui.cpk','effect.cpk','videoa.cpk')){Copy-Input (Join-Path $GameData $name) "PAL4/gamedata/$name" 'user-original'}
Copy-Input (Join-Path $GameData 'PALWorld/q01.cpk') 'PAL4/gamedata/PALWorld/q01.cpk' 'user-original'
Copy-Input (Join-Path $GameData 'Music/p23.smp') 'PAL4/gamedata/Music/p23.smp' 'user-original'
foreach($name in @('WJ001.wav','WJ002.wav','WJ003.wav','WJ025.wav')){Copy-Input (Join-Path $GameData "PALSound/$name") "PAL4/gamedata/PALSound/$name" 'user-original'}
foreach($name in @('roles.p4r','upgrades.p4u','equipment.p4e')){Copy-Input (Join-Path $AndroidOutput "assets/data/$name") "assets/data/$name" 'generated-cache'}
Copy-Input (Join-Path $AndroidOutput 'assets/controllers/JDumy.p4a') 'assets/controllers/JDumy.p4a' 'generated-cache'
foreach($source in Get-ChildItem (Join-Path $AndroidOutput 'assets/actors') -Filter 'actor_*.p4a' -File){Copy-Input $source.FullName "assets/actors/$($source.Name)" 'generated-cache'}
foreach($scene in @('N01','Q01')){
    $proof=Get-Content (Join-Path $AndroidOutput "emulator/arena-cache-Q01-$scene.json") -Raw | ConvertFrom-Json
    $preparedRootProperty = $proof.PSObject.Properties['prepared_root']
    $candidateRoots = @(
        if ($preparedRootProperty) { $preparedRootProperty.Value }
        Join-Path $AndroidOutput 'prepared-data/gob-collision-runtime'
        Join-Path $AndroidOutput 'prepared-data/atomic-distance-runtime'
        Join-Path $AndroidOutput 'assets'
        Join-Path $AndroidOutput 'prepared-data/outdoor-original-runtime'
    ) | Where-Object { $_ }
    foreach ($member in $proof.members) {
        $source = $null
        foreach ($candidateRoot in $candidateRoots) {
            $candidate = Join-Path $candidateRoot $member.member
            if ((Test-Path -LiteralPath $candidate) -and
                (Get-FileHash -LiteralPath $candidate).Hash.ToLowerInvariant() -ceq $member.sha256) {
                $source = $candidate
                break
            }
        }
        if (-not $source) { throw "场景缓存不符既有原包核验：$($member.member)" }
        Copy-Input $source ("PAL4/cache/" + $member.member) 'generated-cache'
    }
}
@{contains_user_assets=$true;runtime_release_asset_free=$true;说明='仅供用户本机向自己的Switch传送；此目录不得作为运行时发布包';files=$records} | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $stage 'local-data-manifest.json') -Encoding utf8
"本地Switch资源已准备：$stage；$($records.Count)个文件；$([Math]::Round(($records | Measure-Object bytes -Sum).Sum/1GB,2)) GiB"
