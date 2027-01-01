# F8 截图格式

原作者：Aither · [原作 0.1.2](https://gitee.com/aitherbunny/pal4-mod-catalog/tree/main/screenshot)。这是基于公共 VK 契约的独立实现，不加载原平台 DLL。

- 加载存档后按 **F8**，手机点上方“截图”。以实际渲染分辨率保存当帧画面，含可见 UI；要拍净屏可配合隐藏界面，手机仍可点同一位置。菜单标题和影片不挂此动作。
- 设置 `format`：`png`（默认，无损）、`jpg`（质量 95）或 `bmp`。编码或写出 PNG/JPG 失败会尝试 BMP；磁盘已满时不保证可保存。在配置中修改并重新激活。为与四档战斗倍速的 F8 共存，可把 `toggle_key` 设为 `Shift+F8`。
- 沿用原作目录名 **snapshoot**，文件名为本地日期时间，同秒同格式追加序号。VK 版写入玩家的私有存档根目录而非游戏安装目录，不需要 Android 公共相册权限。日志 `presentation captured` 记录文件名；原 F12 调试抓图不变。
