# 自动剧情 · VK 版

[道安澜原作](https://gitee.com/asdsay/pal4_mods_by_dodge) · `daoanlan.auto_story` 0.1.0。[原发布说明](https://gitee.com/asdsay/pal4_mods_by_dodge/raw/master/feeds/daoanlan.auto_story/update.json)与同版本作者包的设置清单均已核对。这里用 VK 通用接口独立编写，不含原 DLL，不要求安装修改器。

默认启用。**左上角「手动阅读」暂停自动操作，「自动剧情」恢复**。探索和对白时均可点击或点触；看不到时点右上角「MOD UI +」。按钮只改变本次运行，持久默认值用配置文件 `settings["daoanlan.auto_story"].enabled`（布尔值）。不注册热键，不改后台运行、音量或游戏速率。不要叠加另一个自动操作；移动端自带自动对白、快进和手动确认优先。选项、教学、存档、战斗、影片等不在本包操作范围。

## 作者接口

- [脚本](src/dialogue.ts) 提供 `pal4.rules.dialogue@1.0.0 / advancePage`。宿主需支持 `vk.presentation.advance@1`。只在允许确认的已排版线性对白上调用，输入均为 number：页号 `page`、字数 `length`、已显示完 `finished`、末页 `last`、有语音句柄 `voiced`、实际播放状态 `speaking`、本阶段前台累计毫秒 `elapsedMs`，布尔量为 0/1。返回 `{confirm: 0|1}`。每阶段最多一次实际确认，切页、换代、手动接管重新计时；服务出错时不自动操作。多提供者按普通接口选择。
- [面板](content/panel.json) 的资源键前缀 `ui/panels/playback/` 允许探索面板中的非模态、无场景限定面板同时在对白中显示；普通行商等面板不会带入。手指按下时自动确认让路。
- VK 版文字未显示完约 400 ms 后补字，显示完保留 1100 ms + 每字 35 ms（最多 60 字）。若一段配音跨页，允许翻中间页；末页必须等配音播完。该计时采用 VK 自带阅读节奏，不声称复现 RW 二进制内部毫秒值。

## 复验

用官方基础包、自动剧情和超级速度的默认签名配置运行 `python -B tools/mods/library/tests/daoanlan_playback.py --host <pal4_mod.exe> --profile <配置目录>`，验证真实服务和面板动作。引擎独立测试为 `game/tests/mods/dialogue_advance_tests.cpp`。游戏内可用一段多页语音比较：先切手动并等待，再切自动，核对只推进对白、末页不截断、选择题停住；启用 `PAL4_TRACE_PRESENTATION=1` 时日志 `presentation advance` 仅记录宿主采纳的确认请求，不等同后续剧情已结束。
