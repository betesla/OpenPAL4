[CmdletBinding()]
param(
    [Parameter(Position=0)][ValidateSet('create','start','status','stop','configure-display')][string]$Action='status',
    [string]$ToolRoot='H:\PAL4\Tools\android',
    [string]$OutputRoot='H:\PAL4\objs\pal4-android',
    [ValidatePattern('^[a-zA-Z0-9_-]+$')][string]$Name='pal4_api35_16g',
    [ValidateRange(5554,5682)][int]$Port=5558,
    [ValidateSet('auto','software','swiftshader')][string]$Gpu='auto',
    [string]$EmulatorPath='',
    [switch]$DisableCrashHandler,
    [switch]$DisableVulkan,
    [switch]$RequireVulkan,
    [switch]$NoAudio,
    [switch]$ShowWindow
)
$ErrorActionPreference='Stop'
if ($Port % 2) { throw 'The emulator console port must be even.' }
if ($DisableVulkan -and $RequireVulkan) { throw 'Cannot disable Vulkan while requiring it.' }
$sdk=Join-Path $ToolRoot 'sdk'
$adb=Join-Path $ToolRoot 'platform-tools\adb.exe'
if (-not (Test-Path $adb)) { $adb=Join-Path $sdk 'platform-tools\adb.exe' }
$emulator=Join-Path $sdk 'emulator\emulator.exe'
if ($EmulatorPath) { $emulator=(Resolve-Path -LiteralPath $EmulatorPath).Path }
$env:ANDROID_HOME=$sdk
$env:ANDROID_SDK_ROOT=$sdk
$env:ANDROID_AVD_HOME=Join-Path $ToolRoot 'avd'
$serial="emulator-$Port"
$avd=Join-Path $env:ANDROID_AVD_HOME "$Name.avd"
$image='system-images;android-35;google_apis;x86_64'

function Assert-OurEmulator {
    $current=@(& $adb -s $serial emu avd name 2>$null)
    if ($LASTEXITCODE -ne 0 -or -not $current.Count -or [string]::IsNullOrWhiteSpace($current[0]) -or $current[0].Trim() -ne $Name) {
        throw "$serial is unavailable or does not run $Name. Inspect adb devices and emulator logs."
    }
}

switch ($Action) {
    'create' {
        if (Test-Path $avd) { throw "AVD already exists: $avd. It has not been overwritten." }
        if (-not (Test-Path (Join-Path $sdk 'system-images\android-35\google_apis\x86_64\system.img'))) {
            throw "Install emulator and $image with sdkmanager first."
        }
        $jdk=Get-ChildItem $ToolRoot -Directory -Filter 'jdk-17*' | Select-Object -First 1
        if (-not $jdk) { throw 'JDK17 is required.' }
        $env:JAVA_HOME=$jdk.FullName
        New-Item -ItemType Directory -Force $env:ANDROID_AVD_HOME | Out-Null
        'no' | & (Join-Path $sdk 'cmdline-tools\latest\bin\avdmanager.bat') create avd --name $Name --package $image --path $avd --device pixel_2
        if ($LASTEXITCODE -ne 0) { throw 'AVD creation failed.' }
        $config=Join-Path $avd 'config.ini'
        $settings=[ordered]@{
            'hw.ramSize'='2048'; 'hw.cpu.ncore'='4'; 'hw.lcd.width'='800';
            'hw.lcd.height'='600'; 'hw.lcd.density'='240'; 'hw.keyboard'='yes';
            'disk.dataPartition.size'='16G'; 'hw.gpu.enabled'='yes'; 'hw.gpu.mode'='auto'
        }
        $lines=@(Get-Content $config)
        foreach ($key in $settings.Keys) {
            $lines=@($lines | Where-Object { $_ -notmatch ('^'+[regex]::Escape($key)+'\s*=') })
            $lines+="$key=$($settings[$key])"
        }
        $lines | Set-Content $config -Encoding ascii
        "Created $Name at $avd"
    }
    'start' {
        if (-not (Test-Path $avd)) { throw 'Run create first.' }
        $devices=@(& $adb devices)
        if ($devices -match "^$serial\s") {
            Assert-OurEmulator
            "Already running: $serial ($Name)"
            return
        }
        & $emulator -accel-check
        if ($LASTEXITCODE -ne 0) { throw 'Hardware acceleration unavailable; see emulator -accel-check.' }
        # Windows emulator requires guest RAM plus 512 MiB of available commit.
        # Fail before launching rather than reporting a dead process as ready.
        $ramLine=Get-Content (Join-Path $avd 'config.ini') | Where-Object { $_ -match '^hw\.ramSize\s*=' } | Select-Object -Last 1
        if (-not $ramLine -or $ramLine -notmatch '=\s*(\d+)\s*$') { throw 'Cannot determine AVD RAM requirement.' }
        $requiredMb=[int64]$Matches[1]+512
        $availableMb=[math]::Floor((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory/1024)
        if ($availableMb -lt $requiredMb) {
            throw "模拟器启动前检查失败：系统可用提交空间 ${availableMb} MiB，需要至少 ${requiredMb} MiB。请释放内存后重试；未启动模拟器。"
        }
        $directory=Join-Path $OutputRoot 'emulator'
        New-Item -ItemType Directory -Force $directory | Out-Null
        $arguments=@('-avd',$Name,'-port',"$Port",'-gpu',$Gpu,'-no-snapshot','-no-boot-anim')
        if ($DisableVulkan) { $arguments+=@('-feature','-Vulkan') }
        if ($RequireVulkan) { $arguments+=@('-feature','Vulkan') }
        if ($NoAudio) { $arguments+='-no-audio' }
        if ($ShowWindow) {
            Add-Type -AssemblyName System.Windows.Forms
            $displays=@([Windows.Forms.Screen]::AllScreens | Where-Object {
                $_.Bounds.Width -eq 3840 -and $_.Bounds.Height -eq 2160
            } | Sort-Object DeviceName)
            if (-not $displays.Count) { throw '未枚举到使用 3840×2160 模式的测试屏幕，取消可见启动。' }
            $area=$displays[0].WorkingArea
            $userConfig=Join-Path $avd 'emulator-user.ini'
            $lines=@(if(Test-Path $userConfig){Get-Content $userConfig})
            $lines=@($lines | Where-Object { $_ -notmatch '^window\.(x|y|scale)\s*=' })
            $lines+=@("window.x = $($area.Left+40)","window.y = $($area.Top+100)",'window.scale = 1.000000')
            $lines | Set-Content $userConfig -Encoding ascii
            $displayConfig=Join-Path $avd 'config.ini'
            $displayLines=@(Get-Content $displayConfig | Where-Object { $_ -notmatch '^hw\.lcd\.(width|height)\s*=' })
            $displayLines+=@('hw.lcd.width=800','hw.lcd.height=600')
            $displayLines | Set-Content $displayConfig -Encoding ascii
            $arguments+=@('-no-skin','-fixed-scale')
        } else { $arguments+='-no-window' }
        $previousCrashHandler=$env:ANDROID_EMU_DISABLE_CRASHHANDLER
        try {
            if ($DisableCrashHandler) { $env:ANDROID_EMU_DISABLE_CRASHHANDLER='1' }
            $process=Start-Process $emulator -ArgumentList $arguments -PassThru -WindowStyle Hidden `
                -RedirectStandardOutput (Join-Path $directory 'stdout.log') `
                -RedirectStandardError (Join-Path $directory 'stderr.log')
        } finally { $env:ANDROID_EMU_DISABLE_CRASHHANDLER=$previousCrashHandler }
        if ($process.WaitForExit(3000)) {
            throw "Emulator exited during startup (exit $($process.ExitCode)); inspect $directory/stdout.log and stderr.log."
        }
        "Emulator launched: PID $($process.Id), ADB $serial, visible=$([bool]$ShowWindow). Use status to inspect boot readiness. Logs: $directory"
    }
    'status' {
        Assert-OurEmulator
        $boot=& $adb -s $serial shell getprop sys.boot_completed
        if ($LASTEXITCODE -ne 0) { throw 'Cannot read emulator boot state.' }
        $abi=& $adb -s $serial shell getprop ro.product.cpu.abi
        $display=& $adb -s $serial shell wm size
        if ($LASTEXITCODE -ne 0) { throw 'Cannot read emulator display size.' }
        $vulkan=@()
        if (($boot -join '').Trim() -eq '1') {
            $features=@(& $adb -s $serial shell pm list features)
            if ($LASTEXITCODE -ne 0) { throw 'Cannot read emulator feature list.' }
            $vulkan=@($features | Where-Object { $_ -match '^feature:android\.hardware\.vulkan\.' })
            if ($RequireVulkan -and -not ($vulkan -match '^feature:android\.hardware\.vulkan\.version=')) {
                throw "$serial does not advertise Vulkan; inspect the emulator GPU mode and startup log."
            }
        }
        [ordered]@{ device=$serial; avd=$Name; boot_completed=($boot -join '').Trim(); abi=($abi -join '').Trim(); display=($display -join '; ').Trim(); vulkan_features=$vulkan } | ConvertTo-Json
    }
    'configure-display' {
        Assert-OurEmulator
        & $adb -s $serial shell wm size 800x600
        if ($LASTEXITCODE -ne 0) { throw 'Cannot configure emulator display size.' }
        $display=@(& $adb -s $serial shell wm size)
        if ($LASTEXITCODE -ne 0 -or $display[-1].Trim() -notmatch '^(Physical|Override) size: 800x600$') {
            throw 'Emulator display verification failed; no comparison may be accepted.'
        }
        $display
    }
    'stop' {
        Assert-OurEmulator
        & $adb -s $serial emu kill
        if ($LASTEXITCODE -ne 0) { throw 'Emulator shutdown failed.' }
    }
}
