# 安卓更新：Gitee 发行版

安卓启动器只从构建时指定的公开 Gitee 仓库检查客户端更新。构建时设置
`-Ppal4GiteeReleaseRepo=owner/repo`，或设环境变量
`ORG_GRADLE_PROJECT_pal4GiteeReleaseRepo=owner/repo` 后运行已有的 Android 构建脚本。
不要在 APK 里放 Gitee token。未设置仓库时不显示更新入口，不会回退到旧服务器，
仍可启动游戏。

「关于」显示 APK 版本、UTC 构建日期与 Git 短提交号。用不包含 `.git` 的源码包构建时，
发布者可传入 `-Ppal4GitCommit=<commit>`；未提供时显示「Git 提交未知」。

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
{"releaseNotes":"修复部分战斗音乐缺失。\n修复切换领队后模型不同步。","tag":"android-v0.1.10-c11","versionCode":11,"versionName":"0.1.10","file":"OpenPAL4-Android-0.1.10-arm64-update.apk","size":34154374,"sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"}
```

以上大小和 SHA-256 仅为示例。用 SDK 的 `aapt dump badging <apk>` 获取
实际版本，用 `apksigner verify --print-certs <apk>` 核对上一版本的签名证书；
清单用实际文件大小和 SHA-256。保持相同 applicationId、签名证书和递增的
versionCode。启动器保留下载大小和 SHA-256 校验，Android 系统安装器会校验
包名与签名。清单仅允许跳转到对应的 Gitee raw 地址；APK 下载只允许 Gitee 仓库附件和其 HTTPS foruda 下载站点。

### 0.1.16 起的启动器行为与验收

- 可选字段 `releaseNotes` 是纯文本，最多 1200 个 UTF-16 代码单元，允许换行及制表符，不使用 HTML。整份 UTF-8 清单仍须 ≤4096 字节。旧清单无此字段时显示「暂无更新说明」；旧客户端会忽略新字段。
- 启动时只异步检查清单，不占用游戏数据检查队列。主界面不提供手动检查按钮。同版本、低版本和离线时不弹窗，不显示下载进度。更高的 `versionCode` 才显示图标；点图标、滚动、返回或点「稍后」均不得创建安装会话，只有「更新」发起下载。
- 点「更新」后保留详情弹窗，长说明单独滚动。百分比和唯一的更新进度条固定在说明下方；主页进度条仅在导入时显示。「隐藏」或返回后可再点图标查看同一下载，不得重复下载。下载失败时在弹窗内提示并允许重试；校验完成后关闭弹窗再交给系统安装。
- 保留系统授权和安装确认。只有校验通过且即将提交的会话才保存目标版本、会话号、随机回调标识和时间。系统回调及 `MY_PACKAGE_REPLACED` 复用启动器；后者只在 30 分钟内且版本匹配时尝试打开。安装失败清除记录；普通覆盖安装不主动打开，不请求额外后台启动权限。不能将系统返回安装成功等同于启动器已重新显示。
- 0.1.17 起，替换广播尝试重开后等待 1.5 秒，新启动器未消费该版本回执时才发「更新完成，点击打开」。通知直达启动器，打开即清除；不申请悬浮窗权限。Android 13+ 未授权时仅在用户第一次点「更新」后请求通知权限，拒绝不影响安装；无权限、通知渠道被禁用或旧版尚不支持申请时，提示从桌面打开。
- 回归时用同签名低版本测试包，依次验证无更新、出现图标、稍后、重新查看、下载、确认安装、自动返回或点通知回到新版启动器且不再提示。核对通知在已打开时不重复投递；禁用通知后也能完成安装。用 `tests/test-gitee-update-source.ps1 -AndroidJar <android.jar>` 检查清单字段、允许地址与重开窗口边界。真机核验包含实际 JSON 解析和系统安装，不能用宿主测试代替。

### 旧用户的一次性迁移

如果 0.1.9 或更早的客户端显示 HTTP 403，直接下载 0.1.10 或更新的 APK 覆盖安装
（同 applicationId、同签名，**不要先卸载**）。旧包的更新请求地址不能由服务器侧修改。
