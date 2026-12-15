[CmdletBinding()]
param([string]$SwitchAddress='192.168.1.4',[string]$OutputRoot='H:/PAL4/objs/pal4-switch-test')
$ErrorActionPreference='Stop'
$nro=Join-Path $OutputRoot 'build/pal4_test.nro'
if(-not (Test-Path -LiteralPath $nro)){throw '缺少已构建的NRO'}
$linuxPath=(& wsl.exe -e wslpath -u $nro).Trim()
if($LASTEXITCODE){throw '无法转换WSL NRO路径'}
# hbmenu netloader会自行添加sdmc:/switch/前缀，必须发送相对路径。
$hash=(Get-FileHash -LiteralPath $nro).Hash
& wsl.exe -e /opt/devkitpro/tools/bin/nxlink -a $SwitchAddress -r 3 -p pal4-test/pal4_test.nro $linuxPath
if($LASTEXITCODE){throw 'nxlink传输未完成；请检查hbmenu的netloader状态'}
@{host=$SwitchAddress;port=28280;member='/switch/pal4-test/pal4_test.nro';bytes=(Get-Item -LiteralPath $nro).Length;sha256=$hash;transport_completed=$true;device_version_verified=$false;说明='本地哈希与nxlink传输结果；须另用运行状态确认设备版本'} | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $OutputRoot 'nxlink-runtime-verification.json') -Encoding utf8
'nxlink传输完成，后续通过UDP状态核验实际运行版本。'
