# 场景暂停与逐帧前进 · VK 版

原作：[Aither 0.1.2](https://gitee.com/aitherbunny/pal4-mod-catalog/tree/main/frame-pause)，ID `aither.frame_pause`。依据[该版本说明](https://gitee.com/aitherbunny/pal4-mod-catalog/raw/frame-pause-v0.1.2/frame-pause/README.md)和发布包设置独立编写，不加载原生 DLL。

暂停场景模拟，每按一次单步键推进一个模拟帧。 PC 按 F11 暂停或恢复。暂停后 Shift+F11 每次只前进一帧，长按不连发。若切换键本身含 Shift，单步时去掉 Shift。手机点画面顶部正中的「暂停」，再点右侧「单步」；同时开启净屏时，按钮虽不可见，原触控区仍可用。单步使用当前基础模拟步长；不冻结独立的声音时钟、窗口和录制。建议避开影片、存档、载入及非场景模态界面。

设置 `settings["aither.frame_pause"].toggle_key` 为键盘键名或组合，如 `Ctrl+F9`。保存后重新启动游戏生效。空白、无法解析的键回退到 F11。若与其它控制的暂停键或单步键重复，请改用另一组。 设置属于配置文件，不写入游戏存档。
