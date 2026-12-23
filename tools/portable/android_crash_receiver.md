# Android VK、桌面与 Switch 启动器崩溃报告接收

客户端向 `https://pal4.pal4funs.top/openpal4/android/vk/crash-report` POST
UTF-8 `application/json`，上限 2 MiB。成功返回 200 和 JSON `reportId`。
重试需使用同一 ID 和内容。相同 ID 的不同内容返回 409，需要客户端保留冲突诊断。

将 Python 入口放到 `/opt/openpal4-android-crash-receiver/`，安装随附的 systemd
unit 并启用。后端仅绑定 `127.0.0.1:41827`。将 zone 配置置于 Nginx HTTP
作用域，将两个精确匹配的 `location =` 置于 PAL4 公共 HTTPS server 作用域。
不要合并为正则：已有的 `^~ /openpal4/android/vk/` 下载规则会抢先处理旧接口。核对 `nginx -t`
后平滑重载。

报告保存在 `/var/lib/openpal4-android-crash-reports/`，目录 0700，文件 0600。
服务按已归档的文件数量和字节数限制存储，上限分别为 2,000 份和 256 MiB。
管理员可在私有目录归档或清理旧报告。公网接口只接受 POST，不提供查询或下载。

Windows VK、Linux、Switch 在玩家主动选择上传后使用
`https://pal4.pal4funs.top/openpal4/launcher/vk/crash-report`。部署时同步更新
接收器与 Nginx 路由。复用 Android 的回执、限流、幂等写入和存储配额，不伪造
Android 设备型号、系统 API 或包名。平台以 `platform` 区分；旧 Android
协议保持不变。见 [客户端契约](../../launcher/core/crash_report.h) 及
[本机回环测试](../../launcher/tests/test_crash_receiver.py)。普通退出不产生报告。
