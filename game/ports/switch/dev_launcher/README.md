# P4Dev

> 本目录为旧开发工具，不是正式版中文启动器。需要从原 HOME 图标直接进入
> 中文菜单时，使用 [Switch 玩家版的 HOME 迁移包](../README.md#启动器)。
> 再安装本目录的 NRO 会覆盖该入口、恢复开发工具界面。

本目录是 Switch 平台独有的调试工具，默认构建和发布均不包含 P4Dev。
游戏端协作控制需显式配置 `-DPAL4_SWITCH_DEV_CONTROL=ON`，仅在可信开发网络使用。
该选项生成 `vulkan/pal4_vulkan_dev.nro`（OpenPAL4 Dev Player），不作为正式升级包。
在专门部署 P4Dev 的 SD 卡上，才将它改为下文约定的 `pal4_vulkan.nro` 文件名。
无需恢复旧菜单也可以用[隔离测试入口](bench/README.md)验证数据导入和采样。

独立的 Switch 开发启动器：接收 PAL4 NRO、流式校验和 SD 读回核验，
通过 hbmenu 的 `envSetNextLoad` 与 PAL4 交替运行。

完整架构、路径、安装方法、电脑界面、协议和真机验收清单见
PAL4 Switch 开发调试台（内部资料）。

从仓库根目录运行 `pwsh -File game/ports/switch/dev_launcher/build-launcher.ps1` 构建 ELF，产物默认写入 `output/switch-dev-launcher`。加上 `-Action nro` 可生成 NRO。
本模块不提供后台进程强制结束能力。

启动器1.1增加 `LAST_ERROR`：游戏因错误返回后仍可通过UDP读取
`switch/pal4-test/logs/last-recovery.bin`，控制台 `errors` 会自动选择该入口。
错误恢复条件、测试及限制见[错误恢复说明](../ERROR_RECOVERY.md)。

2026-11-12 已从当前源码重新生成1.1 NRO与同Title ID的HOME forwarder NSP，
整理包在 `H:/PAL4/artifacts/pal4-dev-launcher-20261112/PAL4_Dev_Launcher_1.1_20261112.zip`。
包内 `switch` 目录可合并到SD根目录；已有HOME图标仍加载相同NRO路径，
更新图标的Control元数据才需DBI覆盖安装附带NSP。包内不含游戏程序或原始游戏资源。
控制协议、实际上传接收器宿主测试、NRO版本/录屏字段、NSP解包及ZIP读回校验通过。
打包后已通过FTP更新192.168.1.4的启动器NRO，SD读回SHA-256与本地产物一致：
`2adc00ab2904701ef050932c04a96412ecb84d29bb67bcbcc7bcfae766392d08`。
原NRO已保留备份；当前运行进程须关闭重开才能载入新版，HOME NSP未覆盖安装。
游戏NRO的自动故障恢复须另外随游戏代码更新。

HOME 图标 1.1 与生成的 launcher NRO 均启用 Automatic 系统录屏。
必须覆盖安装新版 HOME NSP，才能使该启动入口的录屏权限生效；仅替换 NRO 不够。
构建、产物路径及真机验证步骤见 [系统录屏说明](../SCREEN_RECORDING.md)。

## 图形界面

P4Dev 默认启用 LVGL，通过 libnx framebuffer 显示单页：Play PAL4、
Check for updates、USB upload 和 Exit。使用方向键选择、A 确认，+ 退出。状态显示游戏是否存在及
USB 传输和校验结果；不再提供 GL3、Vulkan 探针或独立资源和日志页面。

LVGL 构建固定使用 9.2.2。若构建环境无法访问 GitHub，可以将
`P4DEV_LVGL_ARCHIVE` 指向本地同版本归档，SHA-256 校验保持启用。
`PAL4_P4DEV_GUI=OFF` 可构建文字版，或由启动器在 framebuffer 初始化失败时
回退至文字界面。

## USB 上传

图形版选择 **USB upload**。文字版按 **B** 进入，等待时按 **+** 取消。用支持数据
传输的 USB-C 线直连 Windows 电脑，运行：

```powershell
py -3 -m pip install pyusb libusb-package
py -3 game/ports/switch/dev_launcher/p4dev_usb.py <path-to-pal4_vulkan.nro>
```

用 `py -3 game/ports/switch/dev_launcher/p4dev_usb.py --probe` 验证电脑能否打开上传接口。
Windows 上先使用系统已有的驱动，连接失败时尝试已安装的 UsbDk。
上传工具只打开 `057E:3000` 下接口类、子类和协议为 `FF:50:34` 的设备。
DBI 等应用也可能使用相同 VID/PID，应在 P4Dev 首页选择 **USB upload** 再连接。
最近一次 USB 上传的结果记录在 `sdmc:/switch/pal4-dev/usb-upload.log`。

P4Dev 1.7 接收单个文件、多文件或目录。通过 `--root pal4` 选择
`sdmc:/switch/pal4-test/PAL4/`，或通过 `--root vulkan` 选择
`sdmc:/switch/pal4-vulkan/`。目录上传保留子目录关系，只有文件需要传输。

```powershell
py -3 game/ports/switch/dev_launcher/p4dev_usb.py pal4_vulkan.nro
py -3 game/ports/switch/dev_launcher/p4dev_usb.py my-mod --root vulkan --path mods/my-mod
py -3 game/ports/switch/dev_launcher/p4dev_usb.py file1.dat file2.txt --root pal4
```

USB 不检查扩展名或内容格式。包名、shader、UI 和 MOD 由游戏或工具按各自格式
读取。接收端逐文件核对长度、SHA-256 及 SD 读回结果，再替换目标。同名文件只在
替换事务中临时保留，成功后删除临时旧文件。上传中途失败时，之前已经通过校验的
文件继续保留。FAT32 单文件上限是 4 GiB − 1 字节，接收端拒绝越界路径。

直接传单个 NRO 仍默认安装为 Vulkan 测试包。已安装的 HOME forwarder 仍指向同一个
启动器路径。USB 上传 MOD 只负责存放文件，MOD 启用和排序由后续管理界面处理。

## Vulkan 游戏入口

### 在线更新

P4Dev 1.9 的首页 **Check for updates** 在按 A 时主动检查，字符界面用 X。
下载期间可按 **+** 取消。失败后仍可启动之前的 VK 版。更新只安装
`sdmc:/switch/pal4-vulkan/pal4_vulkan.nro`，旁边的 `.previous` 保留上一个 NRO。
最近一次检查的阶段与结果记录在 `sdmc:/switch/pal4-dev/update.log`。

构建时用 `-UpdateBaseUrl` 指定固定 HTTPS 前缀，末尾带 `/`，同时用
`-UpdatePublicKey` 指定由 64 个小写十六进制字符表示的 Ed25519 公钥。普通 HTTPS
目录的清单位于 `latest.txt`，归档位于 `releases/<sha256>/pal4_vulkan.nro`。
托管发行附件也可用 `-UpdateManifestUrl` 和 `-UpdateArtifactUrl` 明确配置。
后者只能用经过签名验证的 `{version}`、`{sha256}` 替换固定模板，例如
`https://gitee.com/owner/project/releases/download/v{version}/pal4_vulkan.nro`。
当前 HTTPS 请求校验证书和主机名，服务端端点应直接返回 HTTP 200。

发布方用 `sign-update.py --version N --nro PATH --private-key PATH --output PATH`
生成 ASCII 清单。签名覆盖第一行 `PAL4VK1 N BYTES SHA256`，不含换行。
第二行是 128 位小写十六进制签名。私钥留在发布机，只将公钥放入构建配置。
先发布 NRO，再发布签名清单。每次发布提高整数版本号，清单 URL 对客户端保持稳定。
无 URL 和公钥的构建仍支持本地启动和 USB 上传。

### 启动

开发启动器的 **Play PAL4** 启动固定路径
`sdmc:/switch/pal4-vulkan/pal4_vulkan.nro`，UDP `LAUNCH_VULKAN` 请求相同入口。
启动前读取该 NRO 的 SHA-256，并以 `--pal4-dev-build=<sha256>` 传给游戏；
`STATUS` 的 `vulkan_ready` 显示启动器启动时或上传结束后检查的文件可用性。
游戏不存在或 hbmenu handoff 不可用时拒绝启动。添加或替换 NRO 后可重启启动器
以刷新状态。旧的 GL3 `LAUNCH`、Vulkan 探针命令和旧版 TCP 上传入口已移除；
保留 Vulkan 网络启动、返回启动器和 USB 上传协议。

该入口仅提供可选择的 handoff，构建、复制 NRO 和真机运行需另行完成。
