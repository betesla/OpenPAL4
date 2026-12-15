[CmdletBinding()]
param(
    [Parameter(Position=0)]
    [ValidateSet('prepare','prepare-world','prepare-actor','prepare-level','prepare-arena','prepare-scripts','prepare-media','prepare-roles','prepare-controller','build','deploy','run','stop','status','logs','capture','test')]
    [string]$Action='status',
    [string]$ToolRoot='H:\PAL4\Tools\android',
    [string]$OutputRoot='H:\PAL4\objs\pal4-android',
    [string]$Device='',
    [string]$GradleProxy='',
    [ValidateSet('arm64-v8a','x86_64')][string[]]$Abi=@('arm64-v8a','x86_64'),
    [ValidateSet('Debug','Release')][string]$BuildType='Debug',
    [ValidateRange(1,10)][int]$BuildWorkers=10,
    [ValidateRange(256,16384)][int]$JavaHeapMb=1024,
    [ValidateSet('ON','OFF')][string]$ModernGamepad='ON',
    [ValidateSet('Vulkan')][string]$Renderer='Vulkan',
    [ValidateRange(-1,99)][int]$LoadSlot=-1,
    [ValidatePattern('^$|^[0-9]+\.[0-9]+\.[0-9]+([.-][A-Za-z0-9]+)*$')][string]$VersionName='',
    [ValidateRange(1,2100000000)][int]$VersionCode,
    [ValidatePattern('^[A-Za-z0-9_]+$')][string]$Scene='Q01',
    [string]$SourceBsp='',
    [ValidatePattern('^[A-Za-z0-9_]+$')][string]$Actor='101',
    [ValidatePattern('^[A-Za-z0-9_]+$')][string[]]$Clips=@('Z01','Z02'),
    [switch]$MovementClips,
    [string]$Position='',
    [float]$Yaw=0,
    [string]$ExtractedRoot='H:\PAL4\Games\Decompressed',
    [string]$ScriptResearchRoot='I:\PAL4\projects\pal4_script_parser',
    [string]$VerifiedScriptRoot='I:\Games\original\gamepatch\gamedata\EditData\script',
    [ValidatePattern('^[A-Za-z0-9_]+$')][string]$WorldGroup='q01',
    [switch]$SkipUnavailableScenes,
    [switch]$AllowNullDiffuse,
    [switch]$NoBundledAssets,
    [switch]$BundledDevelopmentAssets,
    [switch]$OfflineInstaller,
    [ValidatePattern('^[a-zA-Z][a-zA-Z0-9_]*(\.[a-zA-Z][a-zA-Z0-9_]*)+$')][string]$ApplicationId='org.pal4.port',
    [string]$FfmpegRoot='',
    [string]$Sdl2Root='',
    [string]$SdlMixerRoot=''
)
$ErrorActionPreference='Stop'
Import-Module (Join-Path $PSScriptRoot 'adb-device.psm1') -Force
$package=$ApplicationId
$activity='org.pal4.port.VulkanActivity'
if ($NoBundledAssets -and $BundledDevelopmentAssets) { throw '不能同时指定无资产构建和开发资源打包' }
if ($OfflineInstaller -and ($BuildType -ne 'Debug' -or $BundledDevelopmentAssets)) {
    throw '离线安装入口需要 Debug 构建，且由离线打包脚本加入游戏数据'
}
$assetFree = -not $BundledDevelopmentAssets
$assets=Join-Path $OutputRoot 'assets'
if ($assetFree -and $Action -eq 'build') {
    $assets=Join-Path $OutputRoot 'empty-assets'
    if (Test-Path $assets) { throw 'empty-assets 路径已存在，请确认不会打包游戏资产' }
}
$sdk=Join-Path $ToolRoot 'sdk'
$adb=Join-Path $ToolRoot 'platform-tools\adb.exe'
if (-not (Test-Path $adb)) { $adb=Join-Path $sdk 'platform-tools\adb.exe' }
$variant=$BuildType.ToLowerInvariant()
$apk=Join-Path $OutputRoot "app\outputs\apk\$variant\app-$variant.apk"

function Invoke-Adb {
    param([string[]]$Arguments)
    if (-not $script:Device) {
        $script:Device=Resolve-Pal4AdbDevice -Adb $adb
    }
    & $adb -s $script:Device @Arguments
    if ($LASTEXITCODE -ne 0) { throw "ADB failed: $($Arguments[0])" }
}

switch ($Action) {
    'prepare-arena' {
        $validatorBuild=Join-Path $OutputRoot 'host-tests-msvc'
        & cmake -S (Join-Path $PSScriptRoot '..\runtime') -B $validatorBuild -G 'Visual Studio 17 2022' -A x64
        if ($LASTEXITCODE -ne 0) {throw '场景读取器配置失败'}
        & cmake --build $validatorBuild --config Debug --target pal4_portable_scene_data_tests
        if ($LASTEXITCODE -ne 0) {throw '场景读取器构建失败'}
        & python (Join-Path $PSScriptRoot '..\tools\prepare_android_arena.py') $ExtractedRoot $assets --world $WorldGroup --scene $Scene `
            --inspector (Join-Path $validatorBuild 'Debug\pal4_portable_scene_data_tests.exe')
        if ($LASTEXITCODE -ne 0) {throw '真实场景资源准备失败'}
    }
    'prepare-controller' {
        & python (Join-Path $PSScriptRoot '..\tools\prepare_android_actor.py') (Join-Path $ExtractedRoot 'palobject\JDumy\JDumy.dff') `
            (Join-Path $assets 'controllers\JDumy.p4a')
        if ($LASTEXITCODE -ne 0) {throw '原始JDumy资源准备失败'}
    }
    'prepare-roles' {
        & python (Join-Path $PSScriptRoot '..\tools\prepare_android_roles.py') (Join-Path $ExtractedRoot 'database\Pal4db.db') `
            (Join-Path $OutputRoot 'prepared-data\roles.json') --package (Join-Path $assets 'data\roles.p4r') `
            --growth-package (Join-Path $assets 'data\upgrades.p4u')
        if ($LASTEXITCODE -ne 0) {throw '原始Role数据准备失败'}
        & python (Join-Path $PSScriptRoot '..\tools\prepare_android_equipment.py') (Join-Path $ExtractedRoot 'database\Pal4db.db') `
            (Join-Path $assets 'data\equipment.p4e') (Join-Path $OutputRoot 'prepared-data\equipment.json')
        if ($LASTEXITCODE -ne 0) {throw '原始装备数据准备失败'}
    }
    'prepare-media' {
        & python (Join-Path $PSScriptRoot '..\tools\prepare_android_media.py') $ExtractedRoot (Join-Path $assets 'movies')
        if ($LASTEXITCODE -ne 0) {throw '开场视频准备失败'}
    }
    'prepare-scripts' {
        $oracleBuild=Join-Path $OutputRoot 'script-oracle'
        & cmake -S (Join-Path $PSScriptRoot '..\tools\script_oracle') -B $oracleBuild -G 'Visual Studio 17 2022' -A Win32
        if ($LASTEXITCODE -ne 0) { throw 'Original script oracle configuration failed.' }
        & cmake --build $oracleBuild --config Release --target pal4_script_oracle
        if ($LASTEXITCODE -ne 0) { throw 'Original script oracle build failed.' }
        & python (Join-Path $PSScriptRoot '..\tools\prepare_android_scripts.py') (Join-Path $ExtractedRoot 'script\script.csb') `
            (Join-Path $assets 'scripts') --decompiler (Join-Path $ScriptResearchRoot 'tools\decompile_csb.py') `
            --oracle (Join-Path $oracleBuild 'Release\pal4_script_oracle.exe')
        if ($LASTEXITCODE -ne 0) { throw 'NewGame source/original-CSB verification failed.' }
        $validatorBuild=Join-Path $OutputRoot 'host-tests-msvc'
        & cmake -S (Join-Path $PSScriptRoot '..\runtime') -B $validatorBuild -G 'Visual Studio 17 2022' -A x64
        if ($LASTEXITCODE -ne 0) { throw 'Portable source validator configuration failed.' }
        & cmake --build $validatorBuild --config Debug --target pal4_portable_script_tests
        if ($LASTEXITCODE -ne 0) { throw 'Portable source validator build failed.' }
        & python (Join-Path $PSScriptRoot '..\tools\prepare_chapter_scripts.py') $VerifiedScriptRoot `
            (Join-Path $assets 'scripts\chapter') --oracle (Join-Path $oracleBuild 'Release\pal4_script_oracle.exe') `
            --validator (Join-Path $validatorBuild 'Debug\pal4_portable_script_tests.exe')
        if ($LASTEXITCODE -ne 0) { throw 'Validated chapter-source migration failed.' }
    }
    'prepare-level' {
        $coordinates=@($Position.Split(',') | ForEach-Object { [float]::Parse($_,[Globalization.CultureInfo]::InvariantCulture) })
        if ($coordinates.Count -ne 3) { throw 'Supply an explicit -Position x,y,z for resource inspection; script spawn is not executed here.' }
        $converter=Join-Path $PSScriptRoot '..\tools\prepare_android_level.py'
        & python $converter (Join-Path $ExtractedRoot "scenedata\$WorldGroup\$Scene") $assets --scene $Scene --actor $Actor --position @coordinates --yaw $Yaw
        if ($LASTEXITCODE -ne 0) { throw 'Original collision/level conversion failed.' }
    }
    'prepare-actor' {
        $converter=Join-Path $PSScriptRoot '..\tools\prepare_android_actor.py'
        $actorRoot=Join-Path $ExtractedRoot "PALActor\$Actor"
        $clipOptions=@()
        $requestedClips=@($Clips)
        if ($MovementClips) { $requestedClips+=@('C01','C02','C03','C12') }
        foreach ($clip in ($requestedClips | Select-Object -Unique)) { $clipOptions+=@('--clip',(Join-Path $actorRoot "$clip.anm")) }
        & python $converter (Join-Path $actorRoot "$Actor.dff") (Join-Path $assets "actors\actor_$Actor.p4a") @clipOptions
        if ($LASTEXITCODE -ne 0) { throw 'Original actor conversion failed.' }
    }
    'prepare' {
        $converter=Join-Path $PSScriptRoot '..\tools\prepare_android_scene.py'
        if (-not $SourceBsp) { $SourceBsp=Join-Path $ExtractedRoot "PALWorld\$WorldGroup\$Scene\$Scene.bsp" }
        $converterOptions=@()
        if ($AllowNullDiffuse) { $converterOptions+='--allow-null-diffuse' }
        & python $converter $SourceBsp (Join-Path $assets "scenes\$Scene.p4s") @converterOptions
        if ($LASTEXITCODE -ne 0) { throw 'Original scene conversion failed' }
    }
    'prepare-world' {
        $converter=Join-Path $PSScriptRoot '..\tools\prepare_android_scene.py'
        $world=Join-Path $ExtractedRoot "PALWorld\$WorldGroup"
        $sources=@(Get-ChildItem $world -Filter '*.bsp' -Recurse)
        if (-not $sources.Count) { throw "No BSP scenes found in $world" }
        $converted=@(); $unavailable=@()
        $converterOptions=@()
        if ($AllowNullDiffuse) { $converterOptions+='--allow-null-diffuse' }
        foreach ($source in $sources) {
            & python $converter $source.FullName (Join-Path $assets "scenes\$($source.BaseName).p4s") @converterOptions
            if ($LASTEXITCODE -eq 0) { $converted+=$source.BaseName }
            else { $unavailable+=$source.BaseName }
        }
        @{ converted=$converted; unavailable=$unavailable } | ConvertTo-Json |
            Set-Content (Join-Path $OutputRoot 'scene-preparation.json') -Encoding utf8
        if ($unavailable.Count) {
            Write-Warning "Unavailable scenes: $($unavailable -join ', ')"
            if (-not $SkipUnavailableScenes) { throw 'Some scenes failed; see scene-preparation.json. Use -SkipUnavailableScenes only for partial graphics validation.' }
        }
    }
    'build' {
        if (-not $Sdl2Root) { $Sdl2Root=Join-Path $ToolRoot 'downloads/SDL2-2.32.10' }
        if (-not $SdlMixerRoot) { $SdlMixerRoot=Join-Path $ToolRoot 'downloads/SDL2_mixer-2.8.1' }
        if (-not (Test-Path (Join-Path $Sdl2Root 'android-project/app/src/main/java/org/libsdl/app/SDLActivity.java'))) {
            throw 'Provide the SDL2 2.32.10 source directory with -Sdl2Root.'
        }
        if (-not (Test-Path (Join-Path $SdlMixerRoot 'CMakeLists.txt'))) {
            throw 'Provide the SDL2_mixer 2.8.1 source directory with -SdlMixerRoot.'
        }
        if (-not $FfmpegRoot) { throw 'Vulkan requires a Bink-capable FFmpeg build via -FfmpegRoot.' }
        foreach ($arch in $Abi) {
            if (-not (Test-Path (Join-Path $FfmpegRoot "$arch/lib/libavformat.a"))) {
                throw "FFmpeg static libraries for $arch are missing under $FfmpegRoot."
            }
        }
        if (-not $assetFree) {
        if (-not (Test-Path (Join-Path $assets 'scenes'))) { throw 'Run prepare first to provide original scene assets.' }
        if (-not (Test-Path (Join-Path $assets 'scripts\NewGame.trace'))) { throw 'Run prepare-scripts first to verify the restored NewGame source with the original SDK.' }
        if (-not (Test-Path (Join-Path $assets 'scripts\chapter\manifest.json'))) { throw 'Run prepare-scripts to package the validated chapter sources.' }
        if (-not (Test-Path (Join-Path $assets 'data\roles.p4r'))) {throw '先执行prepare-roles准备四个Role记录'}
        if (-not (Test-Path (Join-Path $assets 'data\upgrades.p4u'))) {throw '先执行prepare-roles准备成长属性'}
        if (-not (Test-Path (Join-Path $assets 'controllers\JDumy.p4a'))) {throw '先执行prepare-controller准备控制器资源'}
        if (-not (Test-Path (Join-Path $assets 'arena\Q01\N01\manifest.json'))) {throw '先执行prepare-arena -Scene N01准备真实开场场景'}
        }
        $jdk=Get-ChildItem $ToolRoot -Directory -Filter 'jdk-17*' | Select-Object -First 1
        if (-not $jdk) { throw "JDK17 not found under $ToolRoot" }
        $env:JAVA_HOME=$jdk.FullName
        $env:ANDROID_HOME=$sdk
        $env:ANDROID_SDK_ROOT=$sdk
        $env:Path="$env:JAVA_HOME\bin;$env:Path"
        $javaTemp=Join-Path $ToolRoot 'tmp'
        New-Item -ItemType Directory -Force $javaTemp | Out-Null
        # Recent JDK17 selectors use Windows AF_UNIX. A short, non-8.3 path
        # avoids Invalid argument errors in the workstation's default TEMP.
        $env:JAVA_TOOL_OPTIONS="$env:JAVA_TOOL_OPTIONS `"-Djdk.net.unixdomain.tmpdir=$($javaTemp.Replace('\','/'))`"".Trim()
        # Generated workstation paths and proxy configuration are never committed.
        "sdk.dir=$($sdk.Replace('\','/'))" | Set-Content (Join-Path $PSScriptRoot 'local.properties') -Encoding ascii
        $arguments=@('--no-daemon','--console=plain','--gradle-user-home',(Join-Path $ToolRoot 'gradle-cache'),
            "--max-workers=$BuildWorkers","-Dorg.gradle.jvmargs=-Xmx${JavaHeapMb}m -Dfile.encoding=UTF-8",
            "-Ppal4NativeWorkers=$BuildWorkers",
            '-p',$PSScriptRoot,"-Ppal4OutputRoot=$($OutputRoot.Replace('\','/'))",
            "-Ppal4Assets=$($assets.Replace('\','/'))","-Ppal4Abis=$($Abi -join ',')","-Ppal4ApplicationId=$ApplicationId","assemble$BuildType")
        if ($VersionName) { $arguments+="-Ppal4VersionName=$VersionName" }
        if ($PSBoundParameters.ContainsKey('VersionCode')) { $arguments+="-Ppal4VersionCode=$VersionCode" }
        if ($OfflineInstaller) { $arguments+='-Ppal4OfflineInstaller=true' }
        $arguments+=@("-Ppal4ModernGamepad=$ModernGamepad",
                      "-Ppal4FfmpegRoot=$($FfmpegRoot.Replace('\','/'))",
                      "-Ppal4Sdl2Root=$($Sdl2Root.Replace('\','/'))",
                      "-Ppal4SdlMixerRoot=$($SdlMixerRoot.Replace('\','/'))")
        if (-not $GradleProxy) {
            $settings=Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Internet Settings' -ErrorAction SilentlyContinue
            if ($settings.ProxyEnable -eq 1 -and $settings.ProxyServer -and $settings.ProxyServer -notmatch '[;=]') {
                $GradleProxy="http://$($settings.ProxyServer)"
            }
        }
        if ($GradleProxy) {
            $proxyUri=[uri]$GradleProxy
            if ($proxyUri.Scheme -notin @('http','https')) { throw 'Use an HTTP CONNECT proxy for Gradle, not a JVM-wide SOCKS proxy.' }
            foreach ($scheme in @('http','https')) {
                $arguments+=@("-D${scheme}.proxyHost=$($proxyUri.Host)","-D${scheme}.proxyPort=$($proxyUri.Port)")
            }
        }
        & (Join-Path $ToolRoot 'gradle-8.9\bin\gradle.bat') @arguments
        if ($LASTEXITCODE -ne 0) { throw 'Android build failed' }
        if ($assetFree) {
            Add-Type -AssemblyName System.IO.Compression.FileSystem
            $archive=[System.IO.Compression.ZipFile]::OpenRead($apk)
            try {
                $compiledShaders=@('atomic_basic.vert','atomic_basic.frag','combat_oldtv.frag') |
                    ForEach-Object { "assets/shaders/$_.spv" }
                foreach ($shader in $compiledShaders) {
                    if (-not $archive.GetEntry($shader)) { throw "Vulkan APK 缺少编译后的着色器：$shader" }
                }
                $bundled=@($archive.Entries | Where-Object {
                    $_.FullName.StartsWith('assets/',[StringComparison]::OrdinalIgnoreCase) -and
                    -not $_.FullName.EndsWith('/') -and $_.FullName -cnotin $compiledShaders
                })
                if ($bundled.Count) { throw "无游戏资产 APK 包含意外文件：$($bundled[0].FullName)" }
                $gameFiles=@($archive.Entries | Where-Object { -not $_.FullName.EndsWith('/') -and $_.FullName -match '(?i)\.(cs|csb|cpk|p4[a-z0-9]*)$' })
                if ($gameFiles.Count) { throw "无资产 APK 包含疑似游戏资源：$($gameFiles[0].FullName)" }
            } finally { $archive.Dispose() }
        }
        "APK: $apk"
    }
    'deploy' {
        if (-not (Test-Path $apk)) { throw 'Run build first.' }
        Invoke-Adb -Arguments @('install','-r',$apk)
    }
    'run' {
        Invoke-Adb -Arguments @('shell','am','force-stop',$package)
        $extras=@()
        if ($LoadSlot -ge 0) { $extras=@('--ei','loadSlot',"$LoadSlot") }
        Invoke-Adb -Arguments (@('shell','am','start','-W','-n',"$package/$activity")+$extras)
    }
    'stop' { Invoke-Adb -Arguments @('shell','am','force-stop',$package) }
    'status' { Invoke-Adb -Arguments @('shell','pidof',$package) }
    'logs' { Invoke-Adb -Arguments @('shell','run-as',$package,'cat','files/vulkan-logs/runtime.log') }
    'capture' {
        $stamp=Get-Date -Format 'yyyyMMdd-HHmmss'
        $directory=Join-Path $OutputRoot 'captures'
        New-Item -ItemType Directory -Force $directory | Out-Null
        $remote="/data/local/tmp/pal4-$stamp.png"
        $local=Join-Path $directory "$stamp.png"
        Invoke-Adb -Arguments @('shell','screencap','-p',$remote)
        Invoke-Adb -Arguments @('pull',$remote,$local)
        Invoke-Adb -Arguments @('shell','rm',$remote)
        "Screenshot: $local"
    }
    'test' {
        $build=Join-Path $OutputRoot 'host-tests-msvc'
        & cmake -S (Join-Path $PSScriptRoot '..\..\core') -B $build -G 'Visual Studio 17 2022' -A x64
        if ($LASTEXITCODE -ne 0) { throw 'Host configuration failed' }
        & cmake --build $build --config Debug --parallel $BuildWorkers
        if ($LASTEXITCODE -ne 0) { throw 'Host build failed' }
        & ctest --test-dir $build -C Debug --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw 'Host tests failed' }
    }
}
