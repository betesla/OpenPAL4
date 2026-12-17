# SDL 平台公共层

Windows、Switch、Android 和桌面 Linux 的 VK 玩家通过 `vulkan_player.cmake` 编入同一
`main.cpp` 游戏循环，并使用共享 RmlUI 页面和 ChapterHost 游戏逻辑。
`PlayerHost` 提供平台路径与生命周期，SDL 平台层处理窗口、输入和音频；各平台
仍各自负责 Vulkan surface、媒体与打包。具体依赖和验证边界分别见
[Windows VK](../../ports/windows_vulkan/README.md)、[Switch VK](../../ports/switch/README.md)、
[Android VK](../../ports/android/README.md) 和 [Linux VK](../../ports/linux/README.md)。实现共用不代表设备回归已通过。

## 装配边界

`vulkan_player.cmake` 为平台入口提供共享 SDL 循环和输入；
`vulkan_player_platform.cmake` 组装依赖 Vulkan 的播放器服务。Windows、Switch、
Android 和 Linux 各自先建立渲染目标，再调用这两个接口及
`game/tests/vulkan/player_contracts.cmake` 的应用合约入口。战斗服务位于
`game/app/combat`，RmlUi 页面和视图适配位于 `game/ui/rmlui`；GPU 绘制
适配留在 `game/render/vulkan`。音频与影片实现分别归 `game/media/audio`
和 `game/media/video`。端入口仍负责窗口、资源路径、启动和打包。

旧 Linux、Switch 和 R36S 的 GLES 实验及其当时状态保留在
[移植历史](../../../docs/history/linux/README_中文.md)。
