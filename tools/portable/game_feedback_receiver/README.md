# 游戏反馈接收器

独立于 Android 崩溃接收器。仅监听 `127.0.0.1:41828`，由项目 HTTPS 反向代理提供 `POST /v1/game-feedback`。不提供公开查询、截图下载或统计端点。仅可信代理能访问回环端口；限速在 Nginx，直接本机接入不按 IP 限速。

## 协议

UTF-8 `application/json`，无内容编码；必须有单个 `Content-Length`。全部顶层字段必填：

- `schemaVersion`: 整数 1；`reportId` 与 `testerId` 均为小写标准格式 UUID v4。客户端用 PAL4 专用哈希派生设备匿名标识；设备标识不可用时使用本地持久随机 ID，不发送硬件原码。恢复出厂或更换安卓签名后，派生标识可能变化。
- `nickname`: 最多 64 字符，可为空、可更改；`comment`: 最多 4000 字符，可为空。
- `markers`: 最多 32 个 `{x,y,label}`，x/y 均为 0–1 归一化截图坐标；label 可省略、为 null 或字符串，字符串最多 256 字符。
- `screenshotPngBase64`: 标准 Base64，原始 PNG 最多 5 MiB；最大 8192×8192 且不超过 16777216 像素。校验 PNG 结构、CRC、zlib 流及像素扫描行；图像不加标记或篡改；结构校验不能证明图像来自真实游戏画面。
- `context`: 对象；可包含 platform、version、scene、world、story、ui、x/y/z 及其他维度。嵌套深度最多 6、每个数组/对象最多 64 项、字符串最多 1024 字符、键最多 128 字符。

完整请求最多 8 MiB。首次成功 201，完全相同的报告重试 200；均返回 `{ "reportId": "..." }`。同 ID 不同内容返回 409，输入无效 400，请求过大 413，容量满 507。限流在代理返回 429；其他临时故障可重试。幂等比较基于规范化 JSON 数据及原 PNG 字节；新反馈必须使用新 reportId。

## 安装与管理

将 `receiver.py` 放到 `/opt/openpal4-game-feedback/`，安装随附 systemd unit，并将两个 Nginx 片段分别放入 HTTP 和目标 HTTPS server 作用域。部署前应检查现有 location、端口和 `nginx -t`；本目录不会自动修改既有崩溃接收器。systemd 建立私有状态目录 `/var/lib/openpal4-game-feedback`（0700）；数据为私有 SQLite，受 unit `UMask=0077` 保护。服务容量上限 20000 条或 2 GiB 原始元数据和图片，达到后拒绝新报告；请管理员安排备份与容量管理。备份使用 SQLite 在线备份或停服一致性备份，不要仅复制活动数据库文件。

本机管理员统计（需要状态目录权限）：

```sh
python3 receiver.py --directory /var/lib/openpal4-game-feedback stats
```

输出总报告数、测试员数、每个匿名 testerId 的报告数、最近收到的昵称与时间；昵称以最近提交为准，不把昵称作为身份。测试员 ID 只通过本机管理员命令读取。截图和元数据均存在同一条 SQLite 记录中。不要公开数据库和其备份。

准备正式鸣谢时，可追加 `--exclude-tester TESTER_UUID` 排除内部测试员；只影响本次汇总，不删除记录。

按报告 ID 在本机导出（输出目录的父目录须已存在）：

```sh
python3 receiver.py --directory /var/lib/openpal4-game-feedback export REPORT_UUID --output /private/reviews/report-1
```

输出目录必须不存在，创建时使用 0700，文件使用 0600（在支持 POSIX 权限的系统）；不会覆盖已有目录、文件或符号链接。`screenshot.png` 为原始 PNG 字节，`report.json` 为保存的元数据（不含重复的图片 Base64），`index.html` 是嵌入截图、按归一化坐标覆盖编号标记并显示转义后元数据的离线页面。导出目录包含截图、评论和匿名 ID 等敏感信息，权限和后续传播由管理员负责；目标路径及其父目录由管理员选择和信任，不能作为远程用户输入。导出失败可能留下部分目录，应由管理员检查后处理。HTML 禁止脚本和网络资源；验证 PNG 格式并不证明图片来源真实。此命令不添加公开 HTTP 读取接口。

本机验证：在仓库根目录运行 `python -m unittest discover -s tools/portable/game_feedback_receiver -p test_receiver.py -v`；测试使用临时数据库和随机 loopback 端口。
