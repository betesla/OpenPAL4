# 对白音量 · VK 版

原作：[北风7P](https://space.bilibili.com/109801988)，[pal4plus.dialogue_volume 1.3.0](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/pal4plus.dialogue_volume/update.json)。VK 版用 TS、引擎对白通道 Hook 和通用面板实现，不加载原版 DLL。

- 探索和对白中，PC 按 **[** 降低 5 个百分点，按 **]** 增加 5 个百分点。按下时生效，长按不连发。手机可触摸「对白 −5% / 对白 +5%」，PC 也支持点击。右上角「MOD UI +」恢复收起的按钮。
- 范围 0–300%，默认 100%。按钮「重设对白」恢复当前配置的起始值；默认值在 `settings["pal4plus.dialogue_volume"].volume` 指定，单位为整数百分比。本次运行的调整不写原游戏配置、存档或包。
- 数字提示由已执行动作的真实返回值生成，0 显示 ×，非零按 1–3 档显示波纹；持续 1600 ms，最后 350 ms 线性淡出。只改对白通道，音乐、普通音效、后台策略和静音状态保持原样。
- 同键的面板不能共用，预检会给出冲突按键及两个来源。应调整其中一份作者工程绑定并重新签名，或停用冲突面板。剧情选择、战斗等有独立输入所有者的界面不接收这里的按钮。

## 可复用的通用接口

声明能力 `vk.ui.feedback@1`，参见 [面板](content/panel.json)。`bindings` 的 `press:<键>` 在首个按下沿调用，支持大写英文字母、数字、常用 ASCII 标点和 F1–F12；Ctrl+U、Ctrl+F10 仍归宿主。原先 `key:F6`、`key:F7`、`pad:X`、`pad:Y` 仍在松开时调用。按下沿绑定在面板收起时仍然有效。只将允许出现在对白上的非模态面板放入 `ui/panels/playback/`。

`osd` 是面板可选的动作名到数值提示样式的映射，同包每个动作最多声明一次。动作成功返回 0 到 `maximum` 间整数后，标题 `title`、返回值、后缀 `unit` 和可选的 `segments` 档 `marker` 显示在上部；零值显示 `empty`。持续时间 `durationMs` 为 100–10000 毫秒，`fadeMs` 从 0 到持续时间；过期或切换配置后不再绘制。失败、越界或无声明的回执不会伪造读数。

复验：引擎 `ui_system_tests.cpp` 核对冲突和淡出，`p0_sdl.cpp` 核对按下、连发、字符、抬起和触摸。运行 `python -B tools/mods/library/tests/volume_feedback.py --host <pal4_mod.exe> --profile <仅基础包和本包的默认配置目录>` 验证签名动作及上下界。真实玩家中，在同一配音未结束时连按数次左右方括号，再对比按钮，确认当前语音响应且末次读数淡出。
