# Runs existing hidden Windows Vulkan title drivers serially; no game data is modified.
# PowerShell 7+ is required for literal ArgumentList handling. The caller must first
# enumerate the current displays and coordinate the render/build lane.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$OutputRoot,
    [string]$Exe = 'G:/codex-builds/pal4/windows-vulkan/Release/pal4-windows-vulkan.exe',
    [string]$Data = 'D:/Steam/steamapps/common/Chinese Paladin 4/gamedata',
    [string]$UiAssets = 'G:/codex-builds/pal4/rmlui-crashfix-20261130/tutorial-mask-test-assets',
    [string]$ConfigFixture = 'G:/codex-builds/pal4/vulkan-combat-verify/vk-title-suite-032210/about/config.cfg',
    [string]$MovieSettings = 'G:/codex-builds/pal4/vulkan-combat-verify/vk-gallery-and-departure-032708/movie/pal4.set',
    [string]$PictureSettings = 'I:/Games/original/pal4.set',
    [string]$LoadSave = 'G:/codex-builds/pal4/vulkan-combat-verify/vk-title-suite-032210/load/save/0.dat',
    [string]$NewGameRoute = 'G:/codex-builds/pal4/qingluan-vk-padx/fixtures/bow-input.txt',
    [string]$NewGameWaypoints = 'G:/codex-builds/pal4/vulkan-combat-verify/vk-m01-party-025732/route.txt'
)
$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'PowerShell 7+ is required.' }
foreach ($p in @($Exe,$Data,$UiAssets,$ConfigFixture,$MovieSettings,$PictureSettings,$LoadSave,$NewGameRoute,$NewGameWaypoints)) {
    if (-not (Test-Path -LiteralPath $p)) { throw "Missing required path: $p" }
}
if (Test-Path -LiteralPath $OutputRoot) { throw "Output root already exists: $OutputRoot" }
$OutputRoot = [System.IO.Path]::GetFullPath($OutputRoot)
[void](New-Item -ItemType Directory -Path $OutputRoot)
$exeHash = (Get-FileHash -LiteralPath $Exe -Algorithm SHA256).Hash
$fixtureHashes = @{}
foreach ($p in @($ConfigFixture,$MovieSettings,$PictureSettings,$LoadSave,$NewGameRoute,$NewGameWaypoints)) {
    $fixtureHashes[$p] = (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash
}
[ordered]@{exe=[System.IO.Path]::GetFullPath($Exe);sha256=$exeHash;data=$Data;ui_assets=$UiAssets;fixture_sha256=$fixtureHashes;note='Separate private profiles; screenshots and full visual parity are not verified by this suite.'} |
    ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $OutputRoot 'manifest.json') -Encoding utf8
$cases = @(
    @{name='newgame';args=@('--test-title-new-game','--route',$NewGameRoute,'--route-waypoints',$NewGameWaypoints,'--skip-movies');expected='test title New Game activated via SDL';seconds=25},
    @{name='load';args=@('--test-title-load','M01/1');expected='test SDL title Load reached M01/1 from slot=0';seconds=48},
    @{name='exit';args=@('--test-title-exit');expected='test SDL title Exit dispatched and stopped';seconds=48},
    @{name='render-scale';args=@('--render-scale-percent','75','--test-title-exit');expected='test SDL title Exit dispatched and stopped';seconds=48},
    @{name='movie';args=@('--test-movie-title-input');expected='test Movie SDL unlock, decoded playback, gallery return and title close passed';seconds=48},
    @{name='cast';args=@('--test-cast-input');expected='test Cast SDL title/input/reopen passed';seconds=48},
    @{name='about';args=@('--test-about-input');expected='test About SDL title/input/reopen passed';seconds=48},
    @{name='quiz';args=@('--test-quiz-input');expected='test Quiz SDL success and settings persisted answers=30';seconds=48},
    @{name='picture';args=@('--test-picture-title-input');expected='test Picture SDL original unlock, image and return passed';seconds=48},
    @{name='settings';args=@('--test-title-settings');expected='test SDL title Settings voice applied and returned';seconds=48}
)
$results = [System.Collections.Generic.List[object]]::new()
foreach ($case in $cases) {
    if ((Get-FileHash -LiteralPath $Exe -Algorithm SHA256).Hash -ne $exeHash) { throw 'Executable changed between cases; refusing mixed-version results.' }
    $root=Join-Path $OutputRoot $case.name; $logs=Join-Path $root 'logs'
    [void](New-Item -ItemType Directory -Path $logs)
    Copy-Item -LiteralPath $ConfigFixture -Destination (Join-Path $root 'config.cfg')
    if ($case.name -eq 'movie') { Copy-Item -LiteralPath $MovieSettings -Destination (Join-Path $root 'pal4.set') }
    if ($case.name -eq 'picture') { Copy-Item -LiteralPath $PictureSettings -Destination (Join-Path $root 'pal4.set') }
    if ($case.name -eq 'load') { $save=Join-Path $root 'save';[void](New-Item -ItemType Directory -Path $save);Copy-Item -LiteralPath $LoadSave -Destination (Join-Path $save '0.dat') }
    $arguments=@('--hidden','--data',$Data,'--rmlui-data',$UiAssets,'--logs',$logs,'--save-root',$root,'--no-shadows','--audio-backend','null','--test-seconds',"$($case.seconds)") + $case.args
    $arguments | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $root 'args.json') -Encoding utf8
    $start=[System.Diagnostics.ProcessStartInfo]::new();$start.FileName=[System.IO.Path]::GetFullPath($Exe);$start.WorkingDirectory=$root
    $start.UseShellExecute=$false;$start.CreateNoWindow=$true;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true
    $start.Environment['PAL4_TEST_DISPLAY']='1'
    $start.Environment['SDL_AUDIODRIVER']='dummy'
    $start.Environment['ALSOFT_DRIVERS']='null'
    if ($case.name -eq 'render-scale') {
        # The CLI must win over both the process environment and the private profile.
        $start.Environment['PAL4_RENDER_SCALE_PERCENT']='85'
        Set-Content -LiteralPath (Join-Path $root 'pal4-render.cfg') -Value 'PAL4Render1 0 1 1 67' -Encoding ascii
    }
    # Every case has its own new save root, so no saved monitor/display settings
    # are inherited from the player's profile.
    foreach($arg in $arguments){[void]$start.ArgumentList.Add([string]$arg)}
    $process=[System.Diagnostics.Process]::Start($start)
    $stdout=$process.StandardOutput.ReadToEndAsync();$stderr=$process.StandardError.ReadToEndAsync()
    $timeoutMs=([int]$case.seconds+45)*1000
    if(-not $process.WaitForExit($timeoutMs)){$process.Kill();$process.WaitForExit();throw "Timed out: $($case.name)"}
    $stdout.Result | Set-Content -LiteralPath (Join-Path $root 'stdout.log') -Encoding utf8
    $stderr.Result | Set-Content -LiteralPath (Join-Path $root 'stderr.log') -Encoding utf8
    if ((Get-FileHash -LiteralPath $Exe -Algorithm SHA256).Hash -ne $exeHash) { throw "Executable changed during case: $($case.name)" }
    $exit=$process.ExitCode; $runtime=Join-Path $logs 'runtime.log'
    $matched=(Test-Path -LiteralPath $runtime) -and [bool](Select-String -LiteralPath $runtime -SimpleMatch $case.expected -Quiet)
    $result=[ordered]@{name=$case.name;exit_code=$exit;expected_marker=$case.expected;marker_found=$matched;exe_sha256=$exeHash;logs=$logs}
    if ($case.name -eq 'render-scale') {
        # Check the active attachments, not just the requested percentage logged before surface creation.
        $result['scale_override_found']=$matched -and [bool](Select-String -LiteralPath $runtime -Pattern '\brender_scale_percent=75 scene=\d+x\d+ output=\d+x\d+' -Quiet) -and
            ((Get-Content -LiteralPath (Join-Path $root 'pal4-render.cfg') -Raw).Trim() -eq 'PAL4Render1 0 1 1 67')
        $matched=$matched -and $result['scale_override_found']
    }
    $results.Add($result);$results | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $OutputRoot 'results.json') -Encoding utf8
    if($exit -ne 0 -or -not $matched){throw "Title case failed: $($case.name) (exit=$exit marker=$matched); see $root"}
}
# Cold-read the *same* private Settings profile in a distinct process. This
# phase does not apply settings or create a second display configuration.
$settingsRoot=Join-Path $OutputRoot 'settings';$settingsReceipt=Get-Content -Raw -LiteralPath (Join-Path $settingsRoot 'logs/settings-title-test.json') | ConvertFrom-Json
if (-not $settingsReceipt.display_unchanged -or -not $settingsReceipt.returned_to_title) { throw 'Settings first-pass receipt is incomplete.' }
$expectedVoice=[int]$settingsReceipt.applied_voice
if ($expectedVoice -notin @(0,1)) { throw 'Invalid Settings voice receipt.' }
$coldLogs=Join-Path $settingsRoot 'logs-cold';[void](New-Item -ItemType Directory -Path $coldLogs)
$coldArgs=@('--hidden','--data',$Data,'--rmlui-data',$UiAssets,'--logs',$coldLogs,'--save-root',$settingsRoot,'--no-shadows','--audio-backend','null','--test-seconds','48','--test-title-settings-cold',"$expectedVoice")
$coldArgs | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $settingsRoot 'args-cold.json') -Encoding utf8
if ((Get-FileHash -LiteralPath $Exe -Algorithm SHA256).Hash -ne $exeHash) { throw 'Executable changed before Settings cold read.' }
$start=[System.Diagnostics.ProcessStartInfo]::new();$start.FileName=[System.IO.Path]::GetFullPath($Exe);$start.WorkingDirectory=$settingsRoot
$start.UseShellExecute=$false;$start.CreateNoWindow=$true;$start.RedirectStandardOutput=$true;$start.RedirectStandardError=$true;$start.Environment['PAL4_TEST_DISPLAY']='1'
$start.Environment['SDL_AUDIODRIVER']='dummy'
$start.Environment['ALSOFT_DRIVERS']='null'
foreach($arg in $coldArgs){[void]$start.ArgumentList.Add([string]$arg)}
$process=[System.Diagnostics.Process]::Start($start);$stdout=$process.StandardOutput.ReadToEndAsync();$stderr=$process.StandardError.ReadToEndAsync()
if(-not $process.WaitForExit(93000)){$process.Kill();$process.WaitForExit();throw 'Settings cold read timed out.'}
$stdout.Result | Set-Content -LiteralPath (Join-Path $settingsRoot 'stdout-cold.log') -Encoding utf8
$stderr.Result | Set-Content -LiteralPath (Join-Path $settingsRoot 'stderr-cold.log') -Encoding utf8
if ((Get-FileHash -LiteralPath $Exe -Algorithm SHA256).Hash -ne $exeHash) { throw 'Executable changed during Settings cold read.' }
$marker="test SDL title Settings cold voice=$expectedVoice passed";$runtime=Join-Path $coldLogs 'runtime.log'
$matched=(Test-Path -LiteralPath $runtime) -and [bool](Select-String -LiteralPath $runtime -SimpleMatch $marker -Quiet)
$results.Add([ordered]@{name='settings-cold';exit_code=$process.ExitCode;expected_marker=$marker;marker_found=$matched;exe_sha256=$exeHash;logs=$coldLogs})
$results | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $OutputRoot 'results.json') -Encoding utf8
if($process.ExitCode -ne 0 -or -not $matched){throw "Settings cold read failed: exit=$($process.ExitCode) marker=$matched"}
Write-Output "Title drivers, render-scale override and Settings cold read passed; artifacts: $OutputRoot"
