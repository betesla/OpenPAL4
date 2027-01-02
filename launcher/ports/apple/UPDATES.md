# Apple 更新与自签

源码构建默认离线。正式构建传 `-DPAL4_APPLE_UPDATES=ON`。Apple 工作流保留调用方的
`update_repo` 参数作为开关；非空只启用固定来源，不接受自选仓库。

启动器按设备选择 `ios`、`macos-arm64` 或 `macos-x86_64`。清单和安装包分别先试
CNB OpenPAL4/OpenPAL4，再试 GitHub betesla/OpenPAL4。网络、清单格式或包体大小、
SHA-256 失败时换源，用户取消不重试。下载包时始终使用已选清单的版本和摘要。
两源清单均为 404 才显示未发布。只允许一次同来源 HTTPS 跳转：CNB 到
`asset.cnb.cool`，GitHub Release 到 `release-assets.githubusercontent.com` 或
`objects.githubusercontent.com`，GitHub raw 不跟随跳转。

- macOS 仍须通过本地应用包验证、安装与恢复流程；安装阶段失败不切源。
- iOS 不能自行安装。保存或分享的是已校验的本地 IPA。SideStore / AltStore Classic
  接收成功来源的正式 Release 地址，不接收临时 CDN 地址；外部工具重新下载、
  签名和安装，启动器不能校验该次独立下载或控制其重试。
- 每个 AltSource 版本只有一个下载地址。用 `make_update.py ios <ipa> --alt-source altstore.json`
  默认生成 CNB 地址；另加 `--alt-source-provider github` 可生成独立 GitHub 源。

在仓库根目录运行 `python -B launcher/ports/apple/tests/test_altsource.py` 和
`python -B launcher/ports/apple/tests/test_versions.py`。Apple 工作流用打包结果离线测试
清单、损坏包回退、取消、跳转和外部安装入口。
