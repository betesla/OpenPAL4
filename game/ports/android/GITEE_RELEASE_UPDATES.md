# 安卓更新：Gitee 发行版

安卓启动器只从构建时指定的公开 Gitee 仓库检查客户端更新。构建时设置
`-Ppal4GiteeReleaseRepo=owner/repo`，或设环境变量
`ORG_GRADLE_PROJECT_pal4GiteeReleaseRepo=owner/repo` 后运行已有的 Android 构建脚本。
不要在 APK 里放 Gitee token。未设置仓库会明确提示在线更新未配置，
不会回退到旧服务器，仍可启动游戏。

所有平台可以共用一个公开 Gitee 仓库。0.1.10 起，启动器读取
`https://gitee.com/owner/repo/raw/android-update/latest.json`，不访问匿名发行列表 API。
更新清单只指向同仓库中指定标签的 APK，不接受任意下载地址。

1. 先发布标签为 `android-v<portVersion>-c<versionCode>` 的正式 Release，上传清单指定的 APK。
   APK 命名为 `OpenPAL4-Android-<版本>-arm64-update.apk`；不附带原版资源、存档或签名私钥。
   可将同一份 `latest.json` 附在 Release 中，供仍能访问旧 API 的旧客户端迁移。
2. 匿名下载 APK 并核对大小和 SHA-256，再把 UTF-8 的 `latest.json`（最多 4096 字节）
   更新到 `android-update` 分支根目录。不要提前切换清单或重用已发布的版本码。
3. 匿名读回固定地址，确认清单和 APK 对应，再在旧版本测试包上走一遍检查、下载和覆盖安装。

标签用途分开，例如核心 `core-v0.2.0`、安卓 `android-v0.1.5-c6`、Switch
`switch-v0.1.2`、PC `windows-v0.4.0`。各移植平台版本独立，不要求数值一致。
Android 标签中的移植版本必须等于清单的 versionName（也可显式写 portVersion），
c 后整数等于 APK 的 versionCode，不得重用。可选 coreVersion/coreCommit 只记录
此 APK 基于哪个核心版本/提交，不参与 Android 更新排序。上传附件齐全、验证公开
下载后再向玩家宣布。PC/Switch/核心发行版不需要 Android 附件。

```json
{"tag":"android-v0.1.10-c11","versionCode":11,"versionName":"0.1.10","file":"OpenPAL4-Android-0.1.10-arm64-update.apk","size":34154374,"sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"}
```

以上大小和 SHA-256 仅为示例。用 SDK 的 `aapt dump badging <apk>` 获取
实际版本，用 `apksigner verify --print-certs <apk>` 核对上一版本的签名证书；
清单用实际文件大小和 SHA-256。保持相同 applicationId、签名证书和递增的
versionCode。启动器保留下载大小和 SHA-256 校验，Android 系统安装器会校验
包名与签名。清单仅允许跳转到对应的 Gitee raw 地址；APK 下载只允许 Gitee 仓库附件和其 HTTPS foruda 下载站点。

### 旧用户的一次性迁移

如果 0.1.9 或更早的客户端显示 HTTP 403，直接下载 0.1.10 或更新的 APK 覆盖安装
（同 applicationId、同签名，**不要先卸载**）。旧包的更新请求地址不能由服务器侧修改。
