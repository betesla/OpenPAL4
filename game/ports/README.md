# PAL4 跨平台移植

Windows、Switch、Android、桌面 Linux、iOS 和 macOS 使用共享 SDL 游戏循环、RmlUI 页面和
`ChapterHost`，平台分别提供窗口、音视频、路径及设备生命周期。构建入口见
[Windows VK](windows_vulkan/README.md)、[Switch VK](switch/README.md)、
[Android VK](android/README.md)、[桌面 Linux VK](linux/README.md)、[R36S（ArkOS）](linux/r36s/README.md)、[iOS](ios/README.md) 和 [macOS](macos/README.md)。路线职责与依赖见[项目架构](../../docs/ARCHITECTURE.md)及[构建说明](../../docs/BUILDING.md)。

各平台的游戏和启动器使用[同一份图标定稿](../../assets/branding/README.md)，无需从原版游戏中提取图标。

## 游戏音频目录

标题音乐和游戏内音乐优先读取 `gamedata/Music.cpk` 中的同名 SMP 包；没有归档或缺少指定曲目时，
仍读取 `gamedata/Music/*.smp`。音效与语音独立使用 `gamedata/PALSound.cpk` 或
`gamedata/PALSound/`，两类资源可分别选择归档或散文件。已存在但损坏的音乐包不会静默回退。
归档结构及逐曲校验方式见[音频读取说明](../media/audio/SDL_MIXER_BOUNDARY.md)。

## VK 渲染缩放

在 **设置 → 显示 → 渲染缩放** 选择 50%、67%、75%、85% 或 100%（默认），
应用后从下一帧起生效。该比例分别作用于 3D 场景的宽和高，不改变输出分辨率、
界面大小和渲染距离。
例如 2732×2048 的 iPad 选择 50% 时，场景为 1366×1024，像素量是原来的四分之一，
菜单和文字仍以原分辨率显示。较低的比例会损失一些场景细节，不保证等比例提速。
若设备不支持线性放大或无法创建中间图像，则保持原分辨率。实际生效的比例、场景
与输出尺寸可在运行日志的 `render_scale_percent` 项查看。

此项按设备保存，不进入存档。共用文件格式为 `PAL4Render1 帧率上限 各向异性过滤 渲染距离 渲染缩放百分比`，
旧文件缺少最后一项或该项无效时使用 100%。Android 与启动器共用本机偏好。
单次启动可指定 `--render-scale-percent 75` 或环境变量 `PAL4_RENDER_SCALE_PERCENT=75`；
命令行优先于环境变量，二者都不会自动改写已保存的偏好。指定启动覆盖时，
本次游戏保持该比例，菜单中保存的比例会在不指定覆盖的启动中使用。

## VK 渲染距离

在 **设置 → 显示 → 渲染距离** 选择 1× 到 8× 的整数倍，应用后立即生效。
默认 1× 保持原版。倍率乘在 **设置 → 游戏 → 场景视距** 的基础值上：
近为 1200，远为 1800；例如 2× 时，按距离裁剪的树木等物件分别在 2400 和 3600 处消失。
原有的 50 单位渐隐区随裁剪边界移动。倍率不改变镜头位置、碰撞和交互距离，
也不强制开启剧情已关闭的距离裁剪。高倍率可能降低帧率。

该选项按设备保存，不写入游戏存档。Android 启动器和游戏共用此设置；
其他 VK 平台使用 `pal4-render.cfg`，旧配置缺少倍率时按 1× 处理。

## VK 增强功能：野外遇怪后续播场景音乐

Windows、Android 和 Switch 在游戏主菜单的 **设置 → 游戏** 中开启该项并应用，
默认关闭。只在野外碰怪进入战斗时记录当前循环曲的位置，保留战斗和胜负音乐。
回场仍运行原场景选曲脚本，只有选中相同曲目才从记录位置开始；剧情战、切换曲目、
没有背景音乐、无法取得或定位播放位置时沿用原行为。设置保存在各端的
`pal4-port.set`，不修改角色存档；播放位置仅用于本次战斗。

## 目录入口

| 目录 | 职责 |
| --- | --- |
| [launcher](../../launcher/README.md) | 跨平台启动器，包含共享主题、页面定义、导入、更新、崩溃提示与平台适配 |
| [Apple](apple/) · [iOS](ios/) · [macOS](macos/) | 共享 Apple 启动器、系统适配与分架构打包 |
| [Windows VK](windows_vulkan/) · [Android](android/) · [Switch](switch/) · [Linux](linux/) | 平台入口、宿主、资源部署与打包 |
| Windows RW（内部资料） | Windows x86 对照版宿主、原生 RenderWare SDK 适配与构建 |
| [tools](../../tools/portable/) | 诊断与回归工具。平台加载和部署脚本由各端入口引用 |

共享游戏逻辑在 [core](../core/)，SDL 游戏循环在 [app/sdl](../app/sdl/)，Vulkan 后端在 [render/vulkan](../render/vulkan/)，界面在 [ui/rmlui](../ui/rmlui/)。

早期对照、模块接入和实测记录见跨平台宿主移植记录（内部资料）。
