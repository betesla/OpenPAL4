# PAL4 文档

**跨平台主线统一以 Vulkan 为图形后端目标。** Windows、Switch 和 Android 已有 Vulkan 构建入口。Linux 下的桌面和 R36S（ArkOS）两种构建均待实现。Windows RW 用于对照原版行为和定位差异。

| 想查什么 | 从哪里开始 |
| --- | --- |
| **Windows、Android、Switch 主线回归与验收** | [VK 跨平台回归](VK跨平台回归.md) |
| 跨平台主线、各移植目标与 RW 对照 | [项目架构](ARCHITECTURE.md) |
| VK 版 MOD 系统（S1 无界面装载已验证，尚未接入游戏） | [实施手册](architecture/VK-MOD系统实施手册.md) · [S1 运行与打包](../tools/mods/README.md) · [运行契约与 AI 编辑器](architecture/VK-MOD运行契约与编辑器.md) · [作品覆盖矩阵](architecture/VK-MOD作品覆盖与验收矩阵.md) |
| 画质增强与开放 Mod 扩展规划 | [VK 着色器增强与统一 Mod 系统（设计草案）](architecture/VK着色器增强与统一Mod系统.md) |
| 构建、依赖和平台入口 | [构建说明](BUILDING.md) |
| 多语言与 Crowdin 协作 | [Crowdin 协作指南](i18n/CROWDIN.md) |
| UI 高清素材的制作与验收 | [UI 素材重绘基准](素材重绘基准.md) |
| 发布准备和已查证的限制 | [发布状态](release/STATUS.md)、[Android / Switch 离线审核记录](release/RELEASE_AUDIT_PROGRESS.md) |
| 许可范围和第三方依赖 | [项目许可](LICENSING.md)、[第三方声明](THIRD_PARTY_NOTICES.md)、[许可材料](licenses/) |
| 早期移植过程和按日期记录的验证结果 | [历史档案](history/) |

组件的设计和调试说明与代码同存。可从 [移植层说明](../game/ports/README.md)、[UI 架构](runtime/UI_ARCHITECTURE.md)和[重建进度](research/progress.md)进入。

[仓库首页](../README.md) · [English overview](README.en.md)
