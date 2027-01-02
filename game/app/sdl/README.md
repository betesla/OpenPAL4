# SDL 平台公共层

Windows、Switch、Android、iOS、macOS 和 Linux 的 VK 玩家通过 `vulkan_player.cmake` 编入同一
`main.cpp` 游戏循环，并使用共享 RmlUI 页面和 ChapterHost 游戏逻辑。
`PlayerHost` 提供平台路径与生命周期，SDL 平台层处理窗口、输入和音频；各平台
仍各自负责 Vulkan surface、媒体与打包。具体依赖和验证边界分别见
[Windows VK](../../ports/windows_vulkan/README.md)、[Switch VK](../../ports/switch/README.md)、
[Android VK](../../ports/android/README.md) 和 [Linux VK](../../ports/linux/README.md)。实现共用不代表设备回归已通过。

## 移动端按键与后台进度

Android、iOS 由 `MobileVirtualPad` 统一处理按键映射、场景快捷键和菜单切换。原生覆盖层只负责布局、
绘制和按压事件；切页后丢弃上一页的延迟输入。没有有效自定义布局或原生覆盖层不可用时，继续使用内置
按键。自定义布局不替换移动摇杆和镜头手势。主机端 `pal4-touch-controls-contract` 检查按住、松开、
切页及回退行为。

`BackgroundSession` 合并系统和 SDL 的重复暂停通知，调用 ChapterRecovery 写入单独的 `.resume`。
移动端暂停期间继续处理事件；macOS 仅失焦或最小化时保存进度而不挂起游戏循环，退出时再次更新。
后台存档不使用手动槽位，剧情和战斗中回退到上次可安全保存的场景。

## VK 运行日志

每轮游戏使用一个独立的后台写入线程，按文件内的生成顺序批量写入
`runtime.log` 和 `rmlui-game.log`。游戏线程只序列化状态；后台合并尚未写出的
`status.json`，保留最新一份。状态先写同目录临时文件，再替换旧文件。
状态生成频率、路径和命令行 `--logs` 语义不变。Switch 仍遵守原有的实时/非实时策略。

两份文本日志合用一个最多 256 KiB 的待写批次，后台另持一批。通常聚合约 50 ms，
达到 8 KiB 或收到状态就提前写。写满待写批次且磁盘持续阻塞时会等待空位，不丢行。
线程创建失败时退回同步输出。正常退出、返回启动器或异常展开时会排空并等待线程退出；
强制结束进程可能丢失尚未写出的尾部。存档、设置、崩溃记录和专用测试回执不走这条队列。

## 小游戏手柄操作

确认和取消沿用各平台菜单键位，不要求触屏或模拟鼠标。

- 冰封挣脱（`giEnableSTS(1)`）：30 秒内连续按下并松开确认键 36 次。每次松开计一次，长按不会自动连打。
- 指针机关（`giEnableSTS(2/3)`）：指针进入目标区时按下确认键。不等松开，也不改变原有命中区间和超时判定。

### 华容道与图片拼图

- 十字键或左摇杆移动焦点，左右肩键按关卡中的方块顺序循环选块。大方块挡住方向导航时也能选到小方块。
- 按确认拿起，再用方向推动，每次回中后可再走一格。只有成功移动才扣步数。再按确认或取消放下，空手按取消退出。
- 两种棋盘仍支持方向键、Enter 和 Esc。华容道另支持 Page Up / Page Down 和拖动；图片拼图保留原来的点击规则。

`VulkanHuarongModal` 和 `VulkanJigsawModal` 共用 `PuzzleDirection`，在关闭当帧也拦截场景输入。
选块沿用 RW 版棋盘（内部资料） 的空间搜索规则。
`pal4-vulkan-touch-hud-contract` 覆盖冰封、两种指针、华容道 6 关和图片拼图 12 关；Windows 使用进程内 SDL 虚拟手柄。`pal4_portable_jigsaw_tests` 另用同一套路线逐步检查图片拼图的步数、结果等待和脚本返回。

## 装配边界

`vulkan_player.cmake` 为平台入口提供共享 SDL 循环和输入；
`vulkan_player_platform.cmake` 组装依赖 Vulkan 的播放器服务。Windows、Switch、
Android 和 Linux 各自先建立渲染目标，再调用这两个接口及
`game/tests/vulkan/player_contracts.cmake` 的应用合约入口。战斗服务位于
`game/app/combat`，RmlUi 页面和视图适配位于 `game/ui/rmlui`；GPU 绘制
适配留在 `game/render/vulkan`。音频与影片实现分别归 `game/media/audio`
和 `game/media/video`。端入口仍负责窗口、资源路径、启动和打包。

旧 Linux、Switch 和 R36S 的 GLES 实验及其当时状态保留在
移植历史（内部资料）。
