# 字体替换和高清化 · Aither 0.1.30

[原作](https://gitee.com/aitherbunny/pal4-dialogue-font) · [原更新清单](https://gitee.com/aitherbunny/pal4-dialogue-font/raw/main/update-key-v2.json) · 已核对原签名、ZIP SHA-256 `27a3e5a60029a654916ed4be55fcae793715f7f632e8b12453526b3c662a999d` 和原 DLL 摘要，移植工程不含 DLL、字体或密钥。

开启并重启游戏即可使用；不另装字体时，原游戏自带的对白楷体以 2× 采样显示，两类 UI 均为 1×。

|类别|字体别名设置，空串为原版|高清倍率（写成十进制字符串）|默认|
|---|---|---|---|
|对白|font_file|dialogue_hd_scale|2.0|
|普通 UI|ui_font_file|ui_hd_scale|1.0|
|粗体 UI|bold_font_file|bold_hd_scale|1.0|

倍率 1 到 4，最多 6 位小数。只改变栅格像素，不放大逻辑字号或改变换行宽度。按原作者建议对白 1080p 可试 1.8、1440p 可试 3.6；细笔画过淡时降低倍率。RmlUi 的动态字体走 FreeType，位图标题、图集内文字和预绘贴图不改变。原尺寸和高清共用字体缓存生命周期。单字渲染尺寸上限 256 px，高清面或图集不可用时回到正常尺寸。手机继续沿用现有笔画覆盖增强。缺字回退取决于已安装的原版字库。

### 自选字体（可跨端）

不把电脑上的绝对路径写进锁，也不允许 MOD 读取任意系统文件。在有 Python 和 fontTools 的作者机器用 `python tools/mods/library/converters/user_fonts.py --out <全新私有目录> --dialogue <自选.ttf> --ui <自选.ttc> --bold <自选.otf>`；三个文件参数可只选一项，限制每个 64 MiB，集合取第一个字面。用 `python tools/mods/library/tests/typography.py <私有目录>` 复核中文覆盖与块摘要。

按照普通本地资源包工作流签入生成的 `projects/local.typefaces`，保留旁边的 `store`，与本包一起安装；把 `settings-fragment.json` 中的别名填入本包的对应配置并重新生成锁。PC 和 Android 使用相同别名及字体包，不依赖设备字体目录。移除字体包或清空别名并重启即可还原。请只在有权限的设备上使用自己提供的文件，不对外分发私有字体。本工程未在 Android 管理器中增加原 Windows 本地路径选择器。

### 通用契约

`vk.ui.typography@1`：`presentation/typefaces` 按当前配置选主，映射 Rml 家族名到两个设置键；`file` 为已挂载的 `ui-fonts/` 下无路径别名，`scale` 为十进制倍率字符串。可替换任意已注册的动态字体，不匹配的字体不变。命名冲突由普通资源选择处理。
