function Resolve-Pal4AdbDevice {
    [CmdletBinding()]
    param([Parameter(Mandatory)][string]$Adb,[string]$Preferred='')
    if ($Preferred) { return $Preferred }
    $devices=@(& $Adb devices | Where-Object {$_ -match '^\S+\s+device$'} | ForEach-Object {($_ -split '\s+')[0]})
    if ($LASTEXITCODE -ne 0) { throw 'Could not list ADB devices.' }
    if ($devices.Count -eq 1) { return $devices[0] }
    if (-not $devices.Count) { throw 'No authorized ADB device. Connect the current wireless-debugging address.' }
    # Direct IP and mDNS aliases can represent the same physical phone.
    $identities=@(foreach ($device in $devices) {
        $identity=& $Adb -s $device shell getprop ro.serialno 2>$null
        if ($LASTEXITCODE -ne 0 -or -not $identity) { throw 'Ambiguous ADB transports; provide -Device.' }
        ($identity -join '').Trim()
    })
    if (@($identities | Select-Object -Unique).Count -ne 1) {
        throw 'Several physical ADB devices are connected; provide -Device.'
    }
    $direct=@($devices | Where-Object {$_ -match '^\d+\.\d+\.\d+\.\d+:\d+$'})
    if ($direct.Count) { return $direct[0] }
    return $devices[0]
}
Export-ModuleMember -Function Resolve-Pal4AdbDevice
