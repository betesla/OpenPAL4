# 四人出战（3人/4人自由切换）

原作：**ShiZi-OuO**，`shizi.four_party` 2.0.3。[作者主页](https://gitee.com/ShiZi_OuO/pal4-mods) · [作者更新清单](https://gitee.com/ShiZi_OuO/pal4-mods/raw/main/feeds/shizi.four_party/update.json)

本目录是 VK 版声明式移植，不是作者的 Windows 注入包。依据作者 2.0.3 离线包的公开说明、面板设置和更新记录实现；核对清单中 78,238 字节的 ZIP，SHA-256 为 `efa853ccbca21aa8b8e22bffde7d9a4d97148cd10aea9a620b94aae038bb7386`。工程不随附、不加载原 DLL，也不声称获得了上游二进制的再分发许可。

## 使用

- 配合 `pal4.base`，在支持 `vk.combat.formation@1` 和 `vk.combat.lineup@1` 的 VK 运行时启用。不要与 `pal4plus.four_party` 同时启用；如另有编队包，编队和切换策略两项资源必须都选择本包。
- 管理器布尔设置 `use_four_party` 指定初始模式，默认开启。游戏内按 **F10**，或在探索画面点右上角「队列」后点「出战」，也可在角色队列页操作。手柄 **Y** 只在队列页切换；进入队列或切回游戏后先松开已按住的键。
- 战斗中只有 F10 可以切换，下一场生效；点击、触摸或手柄 Y 不改变本场的出战人数。游戏内选择仅作用于本次会话，重启后沿用管理器配置，不写入剧情存档。
- 仅使用已入队角色，不提前解锁角色。四人到齐时使用弧形站位，三人时恢复原有位置。临时剧情队、额外访客和接管式战斗不由这个控制器重写。

## 复验及边界

以四名主角已在队且无强制编队的私有存档为准。检查默认四人、ATB 和站位；战斗中按 Y 与点击确认不变，按 F10 后确认本场不变、下次三人；在队列页切回四人。验证切焦点不连跳、三人存档不会凭空增加角色。查看游戏 `logs/runtime.log` 的 `formation.control loaded`、`changed`（`deferred=1` 表示下场生效）、`stage layout`。禁用包重启，核对原版三人及无额外入口。

VK 不使用上游注入版的 dlmalloc 补丁或独立 `pal4_4party_mod.log`。管理器、触屏入口和战斗状态显示由跨平台宿主负责，不是对原 DLL 界面逐像素复刻。旧版扩展 HUD 以文字显示第四人；采用扩展状态卡的运行时还应验证精气神变化、增益与减益图标、退场后再进三人战无残留。策略单测源为 `game/tests/mods/formation_control_tests.cpp`；该单测不代替 PC 或手机真机界面验收。
