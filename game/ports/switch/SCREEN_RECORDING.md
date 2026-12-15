# Switch 系统录屏与 SysDVR

Dev Launcher HOME 应用及 PAL4 均使用共享 NACP 策略：
`screenshot=0`（允许）、`video_capture=2`（Automatic）。
规则在 `../tools/switch_capture_metadata.py`，CMake 通过
`../tools/switch_capture.cmake` 生成并校验 NACP。
Dev Launcher HOME NSP 与 PAL4 独立应用 NSP 的打包、解包验证也强制检查这两个字段。

## 启动入口

NRO 内的 NACP 本身不会提升宿主应用的系统录屏权限。
从 Dev Launcher HOME 图标进入时，必须更新图标的 Control NCA，
其 Title ID 保持 `01004f50414c5000`。
从完整内存 hbmenu 进入时，宿主游戏也需要支持录屏；相册 applet 不提供等同能力。
直接运行 PAL4 独立 NSP 时，则由该应用自己的 Control NACP 决定。

现用 nx-hbloader 已根据宿主 Automatic 模式预留 96 MiB。
libnx 文档说明 Automatic 模式不需要应用另行调用
`appletInitializeGamePlayRecording()`；避免重复申请录屏缓冲。

## 2026-11-04 修复产物

目录 `H:/PAL4/artifacts/switch-capture-20261104/`：

- `home-icon/PAL4_Dev_Launcher_1.1.nsp`：通过 DBI 覆盖安装现有 HOME 图标。
- `pal4_dev_launcher.nro`：放到 `/switch/pal4-dev/pal4_dev_launcher.nro`。
- `pal4_test.nro`：放到 `/switch/pal4-test/pal4_test.nro`。

PAL4 NRO 基于已归档的 `debug-0.2.25`，只修改内嵌 NACP 的录屏字节；
程序段、图标、其他资源保持逐字节一致，精确旧版 ELF 仍适用。
此次侧边修复未重编正在迭代的游戏逻辑，也未修改共享游戏构建缓存或重启真机。
Dev Launcher 在独立构建目录编译；HOME 图标重新打包并解包校验 Program/NPDM/NACP。

`capture-verification.json` 记录三个产物的 SHA256、录屏字段及实际验证范围。
四项宿主测试验证元数据保留、重复应用、NRO 程序与其他资源保留、非法资产边界拒绝。
产物配置验证通过，实际系统录屏和 SysDVR 视频/音频尚待真机验证。

安装后彻底关闭旧应用，再从新图标打开 Dev Launcher、启动 PAL4。
先在场景内长按截图键确认系统能保存视频，再用 SysDVR 6.3 USB 或 TCP Bridge 连接。
FTP 只传文件，不会替你注册或更新 HOME 图标的 Control NCA。
支持录屏后不需要再次重启整台系统来应用 NACP，但 SysDVR 模块自身须已随 Atmosphère 启动。

录屏开启与关闭时应分别记录帧时间、内存及长帧，不能将 SysDVR 30 FPS 的视频流帧率
作为 PAL4 是否达到 60 FPS 的判断依据。
