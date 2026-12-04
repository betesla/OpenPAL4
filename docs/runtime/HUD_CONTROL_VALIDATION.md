# 控制器与原场景HUD验证

2026-11-05，wave14。控制器条件模式恢复和重置现在直接刷新实际场景HUD的跑步按钮，
而不是等待下一次绘制时根据模式变化补刷新。

实际`ChapterSceneHudUi`成功加载原`ui.cpk`中的`portrait.xml`后登记刷新回调，
销毁时撤销。该登记独立于场景UI状态的重置；外来所有者不能撤销，重复登记拒绝，
回调自解绑后也不会再被调用。Android在BeginNewGame后、推进第一个脚本帧前准备HUD。
构造仅读取UI资源，不依赖尚未准备的玩家或场景。

安卓模拟器独立CEGUI资源探针已通过：

- 无玩家／场景时提前构造真实HUD，随后销毁并验证回调失效。
- 模式0、1、2分别立即写入实际按钮的`zou`、`pao`、`kuaipao`图片，检查发生在HUD绘制之前。
- 原资源跑步按钮点击、HUD显示／隐藏、小地图交互，以及原有对白、教程资源检查继续通过。

命令、退出码和二进制SHA256：
`H:/PAL4/artifacts/android-mainline-wave14/cegui-result.json`。
此测试读取原始CPK，在800×600 EGL离屏表面绘制，不重启或推进当前游戏。

## 原版F6指针门控接线（wave15）

原版`0x4C02E0`查找`portrait`后读取所有者的`+0xF6`字节，缺失frame返回0。
这个字段由`0x47A940`的MouseDown置1、`0x47A950`的MouseUp清0并重置InputManager；
HUD可见性入口也清0。它不是倒计时剩余秒数，也不是StaticTimer窗口的可见性。
共享代码中的历史名称`GetPortraitTimerFlag`仍保留，但此处按实际字节语义使用。

本轮将原始六个按钮（系统、帮助、跑步、小地图、技能、标记）的真实CEGUI事件接到这两个
共享处理器，指针门控读取同一个实际`MinimapSceneUiState`。绑定不存在或仅登记了旧的
movement刷新回调时，查询会明确失败，不会伪造0。

安卓触控取消不应触发按钮Click。页面会登记一个可撤销的取消端点，将真实平台取消映射到
同一MouseUp／输入重置动作；正常页面事件和没有登记端点的其它页面不变。
该映射是移动端平台输入适配，不声称原版注册了额外的LostCapture处理器。
HUD销毁前先取消自己持有的指针，再撤销端点和门控借用，避免留下捕获或悬空回调。

新增实际资源检查覆盖MouseDown／MouseUp、方向输入重置、取消不Click、隐藏后取消和
持有指针时销毁。完整Android x86_64链接及模拟器原CPK／EGL探针已通过；系统菜单和帮助
探针也通过。命令、退出码与二进制SHA256见
`H:/PAL4/artifacts/android-mainline-wave15/cegui-results.json`。
首次隐藏检查只留下被pointerMove重新选择的系统鼠标指针，原图保留为
`tutorial-output/hud-hidden.png`；测试改为输入注入后隐藏指针，再检查全部RGB为零，未加容差。

ChapterHost当前自由控制入口在状态tick、426D10之后读取这一真实F6字节，阻断移动。
SDL／Switch共用Ui已改为共享ChapterUiSession，并提前创建实际HUD；对白、教程和HUD只推进／
渲染一次System，暂停图形时先销毁页面再释放会话。Linux可执行文件链接通过；本轮没有构建
Switch。这里的局部接线不表示完整424750或同输入游戏帧等价已经通过。

## 局部视觉参考

左侧为此前保存的PC原版Q01截图，右侧为本轮安卓原资源HUD探针。两张图均在
800×600逻辑分辨率，截取原坐标`(764,109)-(800,146)`，以最近邻放大6倍方便查看。
它们不是本轮同输入游戏帧；探针的场景背景为黑色，因此按钮透明边缘会显示背景差异。

![PC原版与安卓HUD探针跑步按钮](H:/PAL4/artifacts/android-mainline-wave14/run-button-pair.png)

下图为两张原始裁剪图的逐通道绝对RGB差，未对齐、未加容差，也未用增强亮度替代原始差值。
1,332个像素中102个不同，最大通道差158；这不是全画面或主线等价验收。

![跑步按钮绝对RGB差异](H:/PAL4/artifacts/android-mainline-wave14/run-button-abs-diff.png)

原图、裁剪范围、哈希和统计见
`H:/PAL4/artifacts/android-mainline-wave14/run-button-comparison.json`。

## 仍未通过的真实资源路径

无敌计时及句柄生命周期的合成测试通过；真实`INVINCIBLE.eft`测试在Linux和安卓均失败，
原因是其集合billboard发射器尚缺实际视觉／quad、相机及匹配数学服务。
完整控制器伤害、全部帧门控和逃跑返回生产者也尚未闭合。
本轮没有安装新游戏APK，也不能将上述UI组件验证计为第一章通过。
