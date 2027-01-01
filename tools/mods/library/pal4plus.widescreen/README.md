# 宽屏与 HUD · 北风7P / pal4plus.widescreen 1.3.4

[原作者](https://space.bilibili.com/109801988) · [原更新源](https://gitee.com/betesla/pal4plus-mods/raw/host-v2/feeds/pal4plus.widescreen/update.json)

启用后重启。大于 4:3 时使用原作 31 页 135 条命名窗口规则，宽度跟随视口，非宽屏撤销。本工程只含布局数据，不含 DLL、原版美术或字体。与其他 `render/quality/viewport` 提供者互斥，管理器中选择一个布局，不要选取另一布局的私有图块。

对照 `widescreen_ui_profiles.cpp` 和仓库 `assets/rmlui/widescreen_rules.json`，将 CEGUI 各窗的绝对宽度、锚点、父窗层次换算成 RmlUi 当前命名父窗的局部 dp。以实际 800×600 设计视口左右各多出的半宽 g 为基准：底栏宽 = 800 + 2g，角色框 X 分别为 71/299/527 + 0.75g，战斗选择浮窗按原规则上移 70dp。小地图按原 265×203 根框靠左下，页面内部继续显示原有 173×173 内容。已有统一字号缩放、点击映射、动态战斗序列、视频和底层 3D 视场不重复接管；不加载 RW 注入或旧版专用字体 DLL。

## 通用接口

需 `vk.ui.viewport@1` 与 `vk.render.quality@1`。在已签名资源 `render/quality/viewport` 提供 JSON：`format:1, units:600, aspect:"wide"|"16:9", images:[], pages:{}`，可选 `nearest` 为布尔设置键，应用仅限 Vulkan UI sampler。页面键为 RML 文件名去扩展、ASCII 小写；行 `[控件名,装饰父窗名或空串,[x,y,w,h,x系数,w系数],{normal:图片序号,...}]`。x、w 分别加水平半宽乘各自系数。非空父窗只创建无焦点、无输入的图片，不能注册按钮。图块 `[ui-atlas/自身ID/xxx.png,[x,y,w,h]]` 必须引用同一签名来源在当前锁赢得的 VFS 或流式资源。状态可选 normal、hover、pressed、disabled、selected。热切换布局需重启；运行中调整视口会撤销不满足比例的几何和图层。界面仍由原 RML 分发键鼠、手柄与触摸，动态行和游戏设置的移动位置不锁死。

## Aither 原素材版（不随工程分发）

`converters/viewport.py` 将已取得的 Aither 0.2.29 或高清重绘版 2.0.14 原包按签名、固定 SHA256 和内部文件摘要验证，再从 CPK 提取 XML / PNG，绝不执行旧二进制。原始 64 份 XML 按 63 页处理（对白选 ScenarioDialog-kuan），两页无有效差分，61 页生效。两个版本不是仅图集倍率不同，17 页控件几何或新增装饰有区别。普通版保留 ui_nearest，默认关闭；均只在 16:9（含一像素舍入误差）应用。普通版世界图动态占位 set:8000 image:0 没有静态贴图，继续由宿主提供。

在 Windows 分别执行 `python tools/mods/library/converters/viewport.py --id <aither.widescreen 或 aither.widescreen_hd_redrawn> --archive <对应zip> --out <私有目录> --tool <pal4_cpk_tool.exe> --stock <原版ui.cpk已解目录> --assets assets/rmlui --sources tools/mods/library/sources.json`。仅首次写入空私有目录；重建另选新目录。执行 `python tools/mods/library/tests/viewport_projects.py <私有目录>` 核对两项目、几何、图块边界及逐块摘要。素材、导出工程、密钥均留在仓外。

验收：独立运行 `viewport_policy_tests.cpp`，三个参数依次给本目录、两个私有工程。实际 UI 以原版 / 本包 / 两个 Aither 包四个互斥档对照，切换 4:3、16:9、21:9，核对标题键鼠与触摸命中、两侧 HUD、物品/技能、战斗指令、对白头像、加载进度与切回恢复。需实测旧界面与新版 RML 复合控件的差异；不主张逐像素相同。
