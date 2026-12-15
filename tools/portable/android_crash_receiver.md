# Android VK 崩溃报告接收

客户端向 `https://pal4.pal4funs.top/openpal4/android/vk/crash-report` POST
UTF-8 `application/json`，上限 2 MiB。成功返回 200 和 JSON `reportId`。
重试需使用同一 ID 和内容。相同 ID 的不同内容返回 409，需要客户端保留冲突诊断。

将 Python 入口放到 `/opt/openpal4-android-crash-receiver/`，安装随附的 systemd
unit 并启用。后端仅绑定 `127.0.0.1:41827`。将 zone 配置置于 Nginx HTTP
作用域，将 exact location 置于 PAL4 公共 HTTPS server 作用域。核对 `nginx -t`
后平滑重载。

报告保存在 `/var/lib/openpal4-android-crash-reports/`，目录 0700，文件 0600。
服务按已归档的文件数量和字节数限制存储，上限分别为 2,000 份和 256 MiB。
管理员可在私有目录归档或清理旧报告。公网接口只接受 POST，不提供查询或下载。
