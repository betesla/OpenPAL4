# 隐藏界面仅保留战斗菜单（剪刀手特供版） · VK 版

原作：[Aither 0.1.2](https://gitee.com/aitherbunny/pal4-mod-catalog/tree/main/battle-menu-beta)，ID `aither.battle_menu_beta`。依据[该版本说明](https://gitee.com/aitherbunny/pal4-mod-catalog/raw/battle-menu-beta-v0.1.2/battle-menu-beta/README.md)和发布包设置独立编写，不加载原生 DLL。

隐藏其他界面，保留可见的战斗转盘、特技、仙术、物品选择及其光标。 PC 按 F10 切换，再按一次恢复。手机点画面顶部中点稍左的「精简」；隐藏后再次点同一位置恢复。隐去的界面仍可能接收输入，操作对话选项、系统菜单前请恢复。两款隐藏方案互斥，只启用其中一个。

设置 `settings["aither.battle_menu_beta"].toggle_key` 为键盘键名或组合，如 `Ctrl+F9`。保存后重新启动游戏生效。空白、无法解析的键回退到 F10。同时启用默认 F10 的四人出战控制时，需先将本包改为其它组合，否则安装预检会提示冲突。 设置属于配置文件，不写入游戏存档。
