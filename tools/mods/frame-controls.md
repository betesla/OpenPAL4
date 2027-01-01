# 拍摄控制：界面分层、暂停和单步

每个作者包可声明任意一个或多个 `presentation/controls/<key>` 文本资源和 `vk.presentation.controls@1`。不同资源键并行加载；同键走普通资源选择。计划与实际运行都从已签名的所选内容、锁定的本包设置读取。无限制使用这些控制不需要原生库或单独移植每个操作系统。

```json
{
  "format": 1,
  "actions": [
    {"id":"mask","key":"F9","effect":"visibility","keep":["commands","selection","menuPointer"]},
    {"id":"pause","key":"F11","setting":"toggle_key","effect":"clock"},
    {"id":"advance","key":"F11","setting":"toggle_key","flipShift":true,"effect":"step","target":"pause"}
  ]
}
```

每一项的 `key` 为默认按键，可选 `setting` 引用当前包的字符串设置。支持单个英文字母、数字、常用半角标点、F1–F12、方向与编辑键，可附 Shift、Ctrl、Alt、Meta 等修饰符，顺序无关。空白或不支持的设置字符串使用预设值；`flipShift` 翻转解析后按键的 Shift 位。按下沿触发一次，忽略重复，松开和失焦释放。Ctrl+F10、Ctrl+U、Esc 保留；针对现有出战快捷键、战斗倍率、剧情控制、面板按键及同组快捷键进行预检，冲突应重绑或禁用其中一项。首次启用或更改配置后重进游戏即可。

`touch` 为可选移动端点击区，如 `{"x":280,"y":8,"width":80,"height":40,"label":"界面"}`，使用 800×600 居中等比设计坐标。一次触摸按下和抬起必须落在同一控件。触控区在净屏时仍然接收输入，但不绘制，避免录进视频。不要把自定义区域覆盖在游戏必须操作的按钮上。上限为一组配置内 64 个控制、单份文档 16 KiB、每个触控区至少 40×40。

- `visibility`：隐藏 HUD 和提示的渲染提交，不关闭窗口，不改游戏变量，不撤销脚本和输入。可选 `keep` 保留命令转盘（commands）、特技/仙术/物品（selection）、仅有这些菜单时的桌面鼠标（menuPointer）、战斗飘字批次（values）、战斗结束页（results）。多个隐藏请求取遮罩并集，释放其中一个只撤回自己的遮罩。场景与影片纹理不属于 HUD。系统通知、设备外部浮层不在引擎控制范围。
- `clock`：暂停实际场景和战斗模拟，不冻结窗口、绘制、声音或独立计时器。`step` 指向同包 clock 的 ID，仅暂停时有效，每次放行一个基础时步（来自当前时钟策略，默认 17 ms）。已有系统暂停时不消耗请求；多个包同时暂停时，各自都允许才前进。不叠乘快进或战斗倍速。上限每个暂停者待执行 32 步。
- 停用、换代或退出章节清空操作状态；不修改存档。配置失效时不接管控制，日志标记 `presentation controls unavailable`。

## 复验

1. `game/tests/mods/frame_controls_tests.cpp` 为独立 C++20 测试，仅需 game 与 nlohmann 头；`game/tests/mods/frame_layers_tests.cpp` 链接项目 RmlUi Core，使用真实多文档上下文和几何颜色记录器，无需打开窗口或游戏文件。
2. 在当前签包工具和宿主更新后，运行 `python -B tools/mods/library/tests/frame_controls.py --host <pal4_mod.exe> --base <基础包配置> --dist <已签库> --out <新私有目录>`。该目录中 screen 含场景暂停与净屏，selected 含场景暂停与战斗菜单版。检查隐藏方案互斥、与默认 F10 的四人出战冲突、改键后成功。
3. 使用上一步输出，执行 `python -B tools/mods/library/tests/frame_controls.py --exe <玩家exe> --data <游戏数据> --out <上步目录>`，只操作它自己创建的私有隐藏玩家，重新枚举测试屏幕；比较 opening/paused.bmp、hidden.bmp、restored.bmp 和回执。自动脚本验证按键、步进、图像变化，并非完整画面对照。
4. 实战仍需用 selected 在有战斗菜单的场景手动复验：F10 后只保留指令和技能/物品选择窗口；鼠标仅在保留的菜单显示时可见；目标指示、伤害数值、状态头像、胜负图章不应残留。关闭后原输入与视觉恢复。手机在探索与战斗分别验证隐藏后能再次触摸原位置恢复。
