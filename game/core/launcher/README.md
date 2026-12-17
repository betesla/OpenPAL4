# 跨平台启动器

共享层不创建窗口、不发起 HTTP 请求，也不启动游戏。界面线程持有单个 `Flow`；
下载和导入在后台工作，结果由界面线程提交。检查更新只读清单，不能进入下载进度。
只有检查发现新版、展示详情、用户确认后才进入下载；校验成功后再交平台安装。
导入可接管后台检查，过期回调不应覆盖导入结果。失败保留离线入口。

| 入口 | 数据 | 更新渠道与交付 |
|---|---|---|
| [Android](../../ports/android/README.md) | 系统文件选择器，content URI 顺序读取 | android-update，APK 比较 versionCode；系统安装器、受限时通知返回 |
| [Switch](../../ports/switch/README.md) | SD 卡，兼容原来的资源和存档分离路径 | switch-update，NRO 校验、备份、替换，能自动重载时重载 |
| [Windows VK](../../ports/windows_vulkan/README.md) | 选本机 gamedata，没有完整游戏包导入 | windows-update，ZIP 校验后暂存，用户手动安装；带参数启动绕过窗口 |

- `launcher_flow.h`：检查、详情、下载、安装和导入的状态转换及进度。Windows 和
  Switch 直接使用；Android 的 LauncherFlow 转发到同一实现。生命周期、文件选择、
  手柄按键、系统权限、安装回调等仍归平台层。
- `update_manifest.cpp`：解析至多 4096 字节的 UTF-8 latest.json，校验平台、版本、
  文件名、tag、大小、SHA-256 和发布说明。Switch 与 Windows 用三段数值版本比较。
  各渠道为相应 Gitee 分支的 latest.json，附件在该仓库相应 tag 的发行版下。
  下载仅允许 HTTPS，禁止跨平台套用其他渠道。无清单不等于有更新。
- `data_import.cpp`：游戏包与存档包分别进入 ImportDataPackage 和 ImportSavePackage。
  共享 ZIP/ZIP64 顺序读取、清单、CRC 和 SHA-256 验证，支持取消。Android JNI 通过
  独立 libpal4_launcher 使用本层，不需要为导入加载 SDL 或图形引擎。
  存档独立打包见[制作器](../../../tools/portable/PAL4_DATA_PACKAGE.md)。
  .pal4save 不要求已有游戏资源；按数字槽号配对，默认跳过冲突。
  显式覆盖前为冲突槽位准备可回滚副本并保留原件于
  `save/.openpal4-save-backups/<批次>/`，其他槽位不动。若需恢复，退出游戏，
  从该批次取回同号存档与配图。完整包的附带存档永不覆盖原档。

## 验证

在 Windows VK 主机构建中构建并运行 pal4_launcher_flow_contract、
pal4_update_manifest_contract、pal4_data_import_contract、pal4_windows_launcher_contract。
测试使用合成内容，不需要服务器、原版存档或电视输出。

Android 另运行 `game/ports/android/tests/test-gitee-update-source.ps1 -AndroidJar <android.jar>`。
可选参数 `-NativeLibraryDir` 指向按主机平台编译的 pal4_launcher 动态库目录
（3 个 launcher_*_jni.cpp 加 update_manifest.cpp、data_import.cpp，C++20，包含 game、
JDK include 及平台 JNI 头目录），可额外跑清单、生命周期、导入与回滚备份合同。
该测试使用制作器生成 .pal4data 和 .pal4save 合成包。主机测试不能替代真机
SD 卡权限、网络证书、NRO 重载、APK 覆盖确认及不同平台存档的游戏内加载验证。
