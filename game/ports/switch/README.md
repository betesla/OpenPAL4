# Switch 章节测试入口

## Vulkan 开发入口

Windows VK 和 Switch VK 共用标题页、RmlUI 菜单和语义手柄导航。
标题接入影片、制作名单、介绍、问答和设置。Switch 显示输出由系统管理，
设置页仍可应用音频和游戏选项。图片画廊接入了共享代码，原 Inject
手柄映射没有标题的 Shift 动作，Switch 手柄上还缺图片入口。
游戏内 L/R 切换可用的主分页，ZL/ZR 切换支持的子分页，A 确认，B 返回。
系统背景使用与 PC VK 相同的 BJ 场景。共用接口见
[Vulkan 跨平台边界](../../../docs/runtime/UI_ARCHITECTURE.md#vulkan-播放器的跨平台边界)。

Vulkan 入口复用 `sdmc:/switch/pal4-test/PAL4/gamedata` 与对应 UI 资源，
独立使用 `sdmc:/switch/pal4-vulkan` 保存配置、存档和日志；着色器由
`romfs:/shaders` 提供。网络可用时复用开发控制端口 36780：只有主菜单
或读档后的场景首帧实际呈现后才报告 ready。`RETURN_TO_LAUNCHER` 在主循环边界请求
正常资源退役后返回开发启动器。网络不可用时仍可离线启动；启动异常写入
`logs/startup-error.log`，普通运行记录为 `logs/runtime.log`。

使用 devkitPro Switch 工具链配置本目录（正式入口仅构建 Vulkan），提供
`NVK_ARCHIVE`、`VULKAN_HEADERS` 和主机端 `glslangValidator`，构建
`pal4_switch_vulkan_nro`。将输出的 `vulkan/pal4_vulkan.nro` 安装到
`sdmc:/switch/pal4-vulkan/pal4_vulkan.nro`。P4Dev 1.8 首页的 `Play PAL4` 或
`LAUNCH_VULKAN` 启动主菜单。测试命令 `LAUNCH_VULKAN_SAVE90` 读取
Vulkan 版独立存档目录的 90 号档。
启动器的构建和部署见 [P4Dev 工具](../../../tools/switch_dev_launcher/README.md)。

### 复制本机游戏资源

Switch VK 可以从 `gamedata/PALSound.cpk` 读取音效和对白。准备 SD 卡时，先在
电脑上将原版 `gamedata/PALSound` 打成一个未压缩的 CPK，避免经 FTP 或 DBI MTP
逐个传送 WAV 和 MP3。命令中的路径指向本机游戏数据、CPK 工具和一个尚不存在的输出文件。

```powershell
python tools/portable/package_sound.py --cpk-tool 'D:/tools/pal4_cpk_tool.exe' --source-dir 'D:/PAL4/gamedata/PALSound' --output-cpk 'D:/staging/PALSound.cpk'
```

- FTP 用 `deploy-data-ftp.py --sound-archive <staging/PALSound.cpk>`，并提供原有
  `--source`、`--host`、`--user` 和 `--record-root`。归档参与逐文件 SHA-256
  读回校验。密码继续从环境变量 `PAL4_SWITCH_FTP_PASSWORD` 读取。
- DBI MTP 用 `deploy-all-data-mtp.ps1 -GameData <gamedata> -SoundArchive <staging/PALSound.cpk>`。
  校验所有传送文件的大小，并读回声音归档核对 SHA-256。
- 用读卡器时，把该归档放到 SD 卡 `switch/pal4-test/PAL4/gamedata/PALSound.cpk`，
  复制其余原版游戏数据时可跳过 `PALSound/`。保留 SD 上已有的松散音频及存档。

两个部署脚本也会自动采用源 `gamedata` 根目录已有的 `PALSound.cpk`。
源没有归档时仍可复制松散音频，也可显式用 `--loose-sound` 或 `-LooseSound`
部署给旧版播放器。有归档时脚本跳过松散音频目录，不会清理设备上已有文件。

Switch Vulkan 试玩默认关闭需要离屏渲染和读回的原版角色投影阴影。
用 `--original-shadows` 可恢复该路径作对照。原版场景光照贴图独立加载。

实体 A 确认、B 返回。读档页用上下选择存档、左右翻页，确认框内左右选择
确定或取消。播放影片时可用 A 或 X 跳过。场景剧情中按住 X 以十倍速推进动作和
普通对白，松开恢复正常速度。教程及剧情选项需要手动确认。场景可操作时 `+` 打开系统菜单，
B 按层返回，L 开关小地图。支持蓄力跳的场景可按住并松开 A，复用原版跳跃
控制。Switch Vulkan 默认启用 `PAL4_MODERN_GAMEPAD`，采用相机相对左摇杆
移动和具有死区的右摇杆视角控制。Switch UI 使用暂存缓冲上传纹理，
覆盖原版对白头像的非二次幂尺寸。写入 `pal4.set` 时先备份旧设置再安装
新文件，避免 libnx 对重命名覆盖的限制。

触摸上方「问题反馈」，或同时按下 − 和 +，即可截取当前游戏画面。反馈页用方向键
选择字段；选中截图后按 A 进入标记模式，方向键移动、A 放置、B 退出标记。
昵称和评论通过 Switch 的系统键盘输入。提交内容与统计方式见
[游戏内问题反馈](../android/README.md#游戏内问题反馈)。

主菜单的三维场景与原版相机方向一致，石阶从画面左侧通向莲台。战斗切回
主画布时立即同步目标尺寸。伤害数字使用当前相机投影和实际视口坐标，玩家与
怪物行动图标跟随原版行动条所在布局。怪物信息面板默认隐藏，战斗教程确认后
关闭 Rml 文档。战斗选中角色或敌人时显示与安卓 VK 相同的目标标记。武器按角色槽位
选择旋转，并随当前手部动画更新。Windows 和 Switch Vulkan 共用原版 D3D9 半像素
采样校正，避免滤波把战斗投影推离脚底。

2026-11-27 真机上已验证完整游戏主菜单，以及测试槽 90 冷读进入
`Q01/Q01` 石溪沉洞门口、恢复角色控制、远程返回 Dev Launcher。
Switch 由 Vulkan 独占 VI 呈现，SDL 仅初始化事件和控制器。主帧绘制到离屏
颜色图像后再复制给 VI。UI 与场景资源路径识别 libnx 设备前缀。
当前工具链的 SDL2 与 libmpv 静态库仍带有 EGL 符号，播放器的构建入口没有独立的 GL3 或 GLES 目标。
主场景按视锥裁剪地形 BSP 分区，以及树木、岩石和房屋等环境模型。
玩家、NPC、敌人及其他动态模型按提交时的实际姿态裁剪。与视锥相交的模型
继续提交，场景事件、碰撞和动画仍按原逻辑更新。天空与独立渲染目标沿用各自的
绘制规则。Q01 洞口同机位真机样本中，环境层测试了 3746 个静态 Atomic，
剔除 3670 个，环境层由约 31 ms 降到约 4.6 ms。
Switch 呈现默认和主线程更新重叠，`PAL4_SWITCH_ASYNC_PRESENT=0` 可用于同步对照。
2026-11-27 的同档 1280×720 真机稳定样本为 24.3–24.4 FPS。
快速调试使用独立 Debug 构建目录、`-g -O0` 和 `--parallel 8`。用于试玩和帧率
验收的 NRO 使用 Release 构建目录和 `-g -O2 -DNDEBUG`。性能采样应记录实际构建类型、
NRO SHA-256 和分辨率。测试槽 90 可记录 BSP、环境层、Vulkan 提交和显示耗时，
以及绘制数和视锥裁剪数。

2026-12-01 的 Vulkan Debug NRO 使用 `-g -O0` 构建，启用现代手柄。
已通过 FTP 安装到 `/switch/pal4-vulkan/pal4_vulkan.nro`，完整读回
SHA-256 为 `b2ad207f06726d657ece31ad1c0a63fc16d54c05eb237dc1a690867d0d9a71fd`。
旧 NRO 保留带时间戳的备份。设备上的原版资源、UI 文件和存档未被替换。

旧 GL3/GLES 构建、试玩和验收记录见 [Switch 历史记录](../../../docs/history/switch/SWITCH_GL3_GLES_HISTORY.md)。
