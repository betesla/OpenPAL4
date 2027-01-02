# 原生高清主菜单与子页

从原版解包目录生成 RmlUi 资源，运行时沿用 MainMenuView 和 Session。无需 MOD 宿主、清单或注入。单独传入 --adaptive-title 时转换主菜单、复用原生文字层并保留 PlayerSettings 页面。追加 --adaptive-ui 时从多比例版解包目录读取子页布局与图集。

## 适用范围

- 保留原版转换入口。未安装可选的 `assets/rmlui/toolbar` 时沿用原版工具栏图标。若已安装该目录，仍校验配置和素材完整性。
- [数据包制作器](../../portable/PAL4_DATA_PACKAGE.md)固定使用仓库里的 [高清母图](../../../assets/rmlui/hd) 和布局。玩家提供原版游戏。默认制作器从玩家本机查找字体，不内嵌字体；源码本地制作优先读取仓库的[四款非商用字体](../../../hd-fonts/README.md)，再分发前须另行核实授权。下方命令供维护母图时从外部工作目录单独转换使用。
- 本次调整不要求启用剧情、跑图或战斗跳过扩展。触屏虚拟按键仍由原先的手柄策略控制。

## 本地输入

- 原版 ui 目录应包含 layouts、imagesets、fonts 等目录。
- 使用含新版御剑地图的多比例版完整 ui 目录。在 0.1.4 大地图版上应用 P35 B 版技能框图集，或使用多比例版 `build/p35b/gamedata/aither_widescreen.cpk` 的解包目录。主菜单和子页可以共用同一 imagesets 目录。--source 仍使用原版 XML，提供游戏绑定的控件身份。
- 使用高清素材归档 2.0.7 的「04 无字背景 / 02 开始菜单 / 主菜单按钮」目录。24 张 RGBA 图均为 528×220，保留各自的枝叶缺口。带字版不可混入。
- 启用 --adaptive-ui 时还需要三态确认底板 confirm.png。可将它放在无字按钮目录，或保留原工程 mods/aither-widescreen-hd-redrawn/assets/redrawn-ui/confirm.png。多比例 ui 目录应包含 picture 和 fonts。
- --picture-blanks 可选，指向高清版 inventory/07-gallery/originals，内含 base-*.png、drawings/buttons.png 和 1x 掩模。传入后用空白底板和实时文字绘制翻页键，省略时使用多比例版自带贴图。
- 使用本地授权的方正隶变简体 `方正隶变简体.ttf` 作为 `--adaptive-title` 的第三个参数。游戏以 pal4-libian 加载。转换会将字体复制到输出目录，分享前须核对字体及美术素材的再分发许可。可直接指定仓库的 `hd-fonts/pal4-libian.ttf`。
- --poetry-font 指向高清版两首诗使用的华文行楷 STXINGKA.TTF。省略时诗句使用传入的方正隶变简体。
- --lisu-font 指向隶书 SIMLI.TTF。物品和锻造的棕色标题使用该字体，省略参数时兼容旧构建，回退到方正隶变简体。游戏运行时从资源包读取字体。
- --simhei-font 指向黑体 simhei.ttf，供战斗人物栏的「精气神」使用。省略时会在方正隶变简体所在目录查找 simhei.ttf 或 SIMHEI.TTF，缺失时给出警告并兼容旧构建，使用系统正文。
- 战斗指令和换人底板来自同一归档的「04 无字背景 / 08 战斗」目录。战斗底边优先使用无字按钮目录内的 `edges.png`，也可沿用工程目录中的 `inventory/16-combat/draw/edges.png`。缺少这张母图时，转换器会回退到多比例版的横条，此时仍有旧图的拼接痕迹。

从仓库根目录运行，使用 Python 3 和 Pillow，将路径替换为本地目录。为每种方案选择独立输出目录。

~~~powershell
python tools/ui/rmlui/convert_ui.py --source <原版ui> --output <输出目录> --adaptive-title <多比例ui/imagesets> <无字按钮目录> <字体文件> --adaptive-ui <多比例ui> --picture-blanks <画廊素材目录> --poetry-font <华文行楷文件> --lisu-font <隶书文件> --simhei-font <黑体文件>
python tools/ui/rmlui/verify_ui.py --source <原版ui> --output <输出目录> --receipt <校验记录.json>
python tools/ui/rmlui/deploy_runtime_assets.py --assets <输出目录> --game-root <新预览目录> --pack-atlases
~~~

## 整版图集与单图

转换阶段保留各张 TGA，便于对比和调色。部署时加 --pack-atlases 将小图分到主菜单、系统栏和队伍、物品及相关菜单、任务插图、画廊影片、共用资源、原版精灵七组。各组按需分页，优先将最长边控制在 2048 像素；超过此尺寸的图单独保留为一页，避免挤占小图页。若 2048 布局的图集总像素比 4096 布局多出 10% 以上，或页数增加超过 25% 且至少多两页，仅当旧布局每页都不超过 2048² 像素时才回退到 4096 布局，避免以显存空间换取过多纹理页。可用 --pack-atlases 3072 调低硬上限。每张图外沿延展 2 像素，图片不旋转、不缩放，落盘后逐张裁回校验 RGBA。上限不足以容纳最长切片和外沿时部署报错。使用 CPU 混合的状态图及已声明裁切区域的图保留单图。

游戏读取 atlases.txt 中的逻辑路径、图集路径和像素矩形。保留控件的 src，通过 RmlUi 的 rect 选择图集区域。同一图集使用同一纹理缓存键，动态切换回原版图片时清除该矩形。图集文件在 skins/atlases 下。省略 --pack-atlases 即部署单图，旧版程序使用单图。图集可减少打开文件和建立纹理的次数，首次使用某组会读入整页。评估手机性能时应分别测冷启动、首次切页、再次切页和峰值内存。

## 文字和层级

默认保留字体的原始宽高比。战斗双字小按钮、结算经验标题按各自母版单独调整，详见对应章节。默认保留原始字重，用字号、字距、行高和基线位置调整排版。可用描边、渐变、阴影和外发光，禁止用同色描边、重复填充或加深字形透明度来加粗。渐变直接替代纯色填充。位图文字与高分辨率采样在两个方向使用同一缩放率。原版 SystemBold 是常规字重的方正小标宋，沿用原字形。

物品和锻造的棕色标题用隶书原字重。物品、装备和锻造的深蓝色表头使用方正隶变简体（`pal4-libian`），字重 600，单侧加粗 0.015 em。装备、仙术和特技页顶部的紫蓝色人名用同一字体，字重 500，单侧加粗 0.01 em。两档都从原始轮廓扩展一次，保持字心和进宽。队伍名牌保留原字重。仙灵和技能标题使用 600 字重，商店金额标题使用 500 字重。

人名的文字层在原位置下移 2.5 dp，使笔画在标题栏内垂直居中。渐变只负责着色。`relative-outline(2 30 #ffffff)` 以 1600×900 下的 30 px 字号和 2 px 白描边为基准。描边半径为实际光栅字号的 1/15，边缘的透明度保留小数像素的覆盖率。普通采样和高清采样分别按各自的字号计算。使用 `--test-system-flow` 验收「新增」「辅助物品」、表头和在队人物的姓名。慕容紫英在队时还会截取熔铸、锻冶和注灵三种图谱。

转换时从原生 RML 按控件名提取 caption-glyph 和 poetry-glyph。绑定后保留原控件的显隐和变体切换，套用高清皮肤后再次检查文字是否被图片覆盖。仙灵标题参考高清制作稿的字距和三段紫色渐变。物品、装备、锻造、任务、仙灵标题和游戏时间标签按各自 1600×900 下的字号与 2 px 描边确定比例。题签、队伍卡和「新」图标等合层素材只在输出副本中还原底板。

frameToolbar 的半透明栏使用 system_frame.rcss 置于分类按钮后。角色页临时抬高关闭按钮后，应移除文档行内层级。回归时按住关闭按钮、拖出再松开，随后用键盘、鼠标切换各系，检查图标与选中光圈是否仍在前景。

## 布局和验收

等比缩放以 800×600 为基准。上下边纹按中线向两侧排布，左右边纹从垂直中线铺开。四角独立贴边，标题跟随窗口中心。当前纹样铺设范围为 9936×4200 逻辑单位。按钮位置以多比例版 MainWindow.xml 为准，标签复用 MainWindow.rml，布局和按下位移在 main_menu.rcss 中维护。转换器参考 4 倍母版的浅色外轮廓和柔光生成 min-resolution 样式，按实际 UI 缩放率选择整数描边和柔边。仙剑探密的缺口按右上角枝叶透明度补齐。原版通关装饰仍由 youxia 和 youxia1 控件控制。

在启用 BUILD_TESTING 且包含 RmlUi 菜单测试的构建中，将 PAL4_ADAPTIVE_TITLE_RML 指向生成的 layouts/MainWindow.rml 绝对路径。构建 pal4-adaptive-title-tests 后运行 ctest -R pal4-adaptive-title。测试在同一 RmlUi 上下文切换十二组尺寸，检查标题水平居中、按钮边界、中心命中、悬停与按下效果层数、设置和丹青绘卷切换。测试使用空渲染器，不能验证像素或游戏跳转。

读档、影片列表、游戏讯息、仙剑探秘和问答使用全视口根节点。编译时将固定大小的 UnifiedAreaRect 转成父元素百分比加 dp 偏移，边框按 XML 顺序叠放。影片播放页在高屏上保留居中的 600 逻辑高度。主菜单读档与游戏内系统读档分别处理。存档卡、头像及滚动条由 SlotList 动态生成，高清图像从 List 的 data-card 和 data-bar 属性读取，缩略图继续来自玩家存档。

将 PAL4_ADAPTIVE_LOAD_RML 指向生成的 layouts/loadWindow.rml，构建 pal4-adaptive-load-tests 后运行 ctest -R pal4-adaptive-load。实机使用独立测试存档目录和 --hidden --test-title-load M01/1，需准备目标场景匹配的存档。--test-cast-input、--test-about-input、--test-quiz-input 和 --test-movie-title-input 各自单独运行，影片测试需要仅解锁第一部的测试配置。检查日志目录中按实际视口尺寸保存的截图。

丹青绘卷的五列缩略图在 4∶3 至 16∶9 之间调整间距。使用已解锁的独立测试配置运行 --test-picture-title-input，检查 title-pictures.bmp 与 title-picture-view.bmp。仙剑问答在首次显示说明时保存 title-quiz-tutorial.bmp。蓝色遮罩应独立铺满视口，说明卷轴保持比例并居中。共用确认框由九宫格和实时文本组成，换行和弹窗高度仍由游戏决定。

角色页保留右侧 75 个逻辑单位，四个角色槽在剩余区域居中。姓名框从图集定义引用的实际文件裁切，在原字区域用两侧同一行的颜色插值，再绘制角色名。侧栏固定上下两端，高屏只延长中段。使用 --load-slot 与 --test-open-system 检查角色数据和工具栏，另行运行 --test-system-flow、--test-system-back-input 和 --test-equipment-gamepad 检查切页、返回与键鼠手柄交互。

道具、装备、仙术与特技共用多比例版的右侧分类按钮。保留高清素材归档中「04 无字背景 / 09 文字与标题 / 竖排光柱」相对主菜单按钮的目录结构，转换器可以组合原光柱和动态标题。列表分隔线、选中框、滚动条和已装备图标按原始尺寸使用高清裁片。仙术和特技共用 magicWindow，运行时根据原图标标识切换五灵、技能类别和学习状态。

令 W、H 为窗口除以缩放率后的逻辑宽高，P=(W−800)/2，E=(H−600)/2。三页清单从 x=P+338 开始，右栏从 x=W−76 开始。装备的属性和六个穿戴槽共用 kuang7 横框，宽 706，高 137，顶部为 385+2E−min(36,0.18E)。调整窗口时，头像和整条横框一起移动，装备槽不单独跟随右上列表。

锻造和任务共用双栏位置，左栏和右栏从 P+8 和 P+338 开始，高屏仍贴顶。锻造说明框和属性框各自内缩 31。锻冶和注灵按图谱筛选装备类别，只有多个类别可选时才显示翻页箭头。使用有多个可用类别的存档运行 --test-system-flow，核对左右箭头切换及返回，检查 system-strengthen-next.bmp。测试不消耗材料。

任务页在任务提示和剧情章节之间切换时，同时更新竖题签和列表标题。插图在 P+39 的左框内，描述框从 P+37 开始。转换器按文件内容去重 ui/quest 内的插图，运行时按任务图片名选择对应图集区域，缺图时继续读取游戏资源。检查 system-missions.bmp 和 system-chapters.bmp，确认插图、长文滚动区域与当前列表匹配。

系统设定的音量、选项和统计框从 P+41、P+40、P+40 开始，顶部依次为 0、125、257。高屏只将右侧四个按钮和底部工具栏下移，左侧题签始终在光柱和角饰之上。统计区使用游戏文本 156–167。收集率按当前数据库中能识别的已发现编号计算，战斗数据合并原版 pal4.set 的累计计数和开源版存档内的战斗计数。

系统设定的音量标签、四个栏目名和右侧两行圆钮用方正隶变简体。十个小按钮通过 --lisu-font 使用隶书，未提供时回退到方正隶变简体。四个圆钮共用常态浅蓝、悬停浅金和按下青色的渐变描边。relative-outline 的第四个参数为渐变终色，省略时保持单色。两行字在中间色处衔接，内外描边随字号同步缩放。指针离开后，当前页面恢复储存紫、读取绿或设定金的选中底色。

按下时，四张高清母版的描边在上、中、下三处的平均色约为 `#78F4F2`、`#4ED3DB`、`#2CB7C9`，取自 `09-system/save-load/weight/assets.json`。按下底板的两行文字之间夹有青色描边，直接取横截面会把亮色扩成圆环。转换时从各自的蓝色底板采样，排除字迹、青边和金属圈，用邻近的底色补齐空隙，保留原有的下方反光。

只有圆钮的文字层使用高分辨率采样。按 UI 缩放率分档，低于 1.35 倍时取 3 倍采样，达到 1.35、2、2.75 倍时依次切换为 2.5、2、1.5 倍。两轴按同一比例还原，显示字号仍为 17 dp 和 19 dp，彩色描边和内边分别为字号的 1.23/17 和 0.15/17。检查「读取游戏」和「系统设定」的底板有无亮圈，并对照上下两行的青色过渡。

使用 --test-system-back-input 验证指针交互。system-discs.bmp 记录常态，disc-*-hover.bmp 和 disc-*-pressed.bmp 分别记录实际悬停与按下。按住后移出按钮再松开，system-discs-released.bmp 中的四个按钮应与常态一致。检查 system-save.bmp 和 system-settings.bmp 时还要核对选中态与小按钮的字形。

储存和读取共用四行档位和十个分页按钮。储存为紫底、读取为绿底，空档为蓝底。系统内的档位框从 P+42 开始，保持贴顶。标题页读取和场景存档点使用各自的独立居中布局，场景存档点的遮罩铺满视口。将 PAL4_ADAPTIVE_LOAD_RML 指向转换后的 loadWindow.rml，运行 pal4-adaptive-load 测试三个入口的布局与分页命中。在隔离的存档副本上运行 --test-system-save-slot、--test-system-load、--test-title-load 和 --test-save-point-slot，分别检查 system-save.bmp、system-load.bmp、title-load-list.bmp 和 save-point.bmp。储存测试会写入指定槽位。

商店的说明框、清单、金额栏和买卖印章分别从 P+21、P+338、P+369、P+263 开始。角色栏贴右，确认和取消栏贴底。在高屏上，商品、莲花和光效的投影上移 E，保持与说明框的相对位置。使用太平村的 shop010、shop020 路线并指定 --test-store-trade-only，核对 trade-selector.bmp、trade-buy.bmp、trade-confirm.bmp 和 trade-sell.bmp。shop010 还会长按数量箭头并生成 trade-quantity.bmp。

将 PAL4_ADAPTIVE_SYSTEM_LAYOUTS 指向已转换的 layouts 目录，构建 pal4-adaptive-system-tests 和 pal4-adaptive-trade-tests，运行 ctest -R "pal4-adaptive-(system|trade)"。测试包含 4∶5 临界值、竖屏、超宽屏、切回 4∶3、六个装备槽与左右翻页键命中。实机系统流程需要已解锁对应技能的存档，可检查 system-property.bmp、system-stunt.bmp 和 system-magic.bmp。手柄测试使用有多名队员及多件装备的存档，检查 system-equipment.bmp。

主菜单测试需覆盖按下后拖出再松开、松开后移出、离开窗口、按住鼠标切换方向键，以及子页返回。移出后按钮的 hover、active 和鼠标产生的 focus 均应清除。鼠标停留时允许正常悬停，方向键仍显示当前选项。

## 商店预览与数量操作

商店把商品、莲花和 LH 光效一起沿世界 Y 轴上移 20 个单位，再按窗口比例对齐到顶部。原版说明框上边为 315 设计像素，花托会被框体遮住一部分。装备和道具页保留各自的原始位置。调整窗口宽高时，检查同一模型的横纵像素比例。

在买入列表单击装备或图谱会打开确认框。普通物品没有待结算数量时，单击商品行会暂选 1 件，取消时撤回。数量箭头保留批量调整功能。PC 下 A 减少、D 增加，长按约 400 ms 后每 100 ms 连调一次。测试时同时检查松键、失焦、切行和确认弹窗，确认不会继续连调。卖出仍走原确认流程。

## 场景探索

桌面模式下，minimap 的 203 dp 高根面板贴左下。地图内框从左侧 2 dp 开始，底边距屏幕下沿 28 dp。高清布局以 173×173 个地图格为固定视野，按显示范围同步缩放地图、人物朝向和商店图标。触控模式将地图与探索操作移至左上，单独翻转底板，罗盘、地名、技能和路标保持正向。使用原始布局时保留原有地图视野。

portrait 的队长头像贴右上，精、气状态条放在头像下方，问号在重叠区优先响应。角色、服装、行走模式和探索技能由运行时选图，转换器通过原版裁片位置绑定对应高清图片。检查切换队长、问号与头像重叠处、点头像开关菜单及触控布局切换。

跳跃提示随角色头顶重新投影，箭头以 56 dp 宽的动画框对准投影中心。蓄力条宽 296 dp，底边距屏幕下沿 23 dp。用隔离存档运行 `--test-marker-input` 保留 `hud-collapsed.bmp` 和 `hud-expanded.bmp`。使用 `--test-jump-action` 配合跳跃区的路线和存档，检查 `jump-hint.bmp`、`jump-charge.bmp` 以及 `jump-action.jsonl` 中的飞行和落地记录。用 `--test-help-flow` 验证帮助入口与返回。

## 剧情对白和分支选择

`ScenarioDialog` 的半透明底板从屏幕底边向上覆盖 126 dp。底板采用多比例版的 `AdaptiveDialogFill`，向左右各延伸 4000 dp。立绘、文字和提示箭头作为一组居中贴底。运行时的 `ScenarioDialog::Layout` 根据发言方向安排这三个控件，立绘继续读取原版 9 张图集。姓名随正文使用 `dialog_simsun` 对应的 `kai.ttf`，保留原来的冒号换行、颜色标记、逐字显示和分页。翻页提示沿用 `sanjiao` 的两帧时钟，每帧 0.2 秒。

`SelectDialog` 以可见边框的水平中线对齐屏幕中心。左边缘距中心 139 dp，顶部保留中心向上 120 dp 的锚点，选项向下增加。题头宽 278 dp、高 65 dp，每个选项和底边各高 24 dp。键盘选中用金色光条，鼠标悬停用青色光条，按下用金色。用 `pal4-vulkan-story-choice-contract` 检查改变窗口尺寸、选项增减、鼠标取消和键盘环绕。题目和选项均由脚本提供。

Windows 隐藏回放可用 `--start-new-game --skip-movies --test-fast-dialogue --test-seconds 60` 在开场第二句云天河的对白停止，检查 `frame.bmp`。用客房存档副本运行 `game/tests/routes/q03_liu_day_rest.json` 的两个分支，检查 `story-choice.bmp` 和 `test-scene-rest.json`。太平村主线 90100 的出村事件 `func1024` 可用 `--test-story-choice-index 2` 留存三选一，再核对回到场景。测试用地名列表仅用于检查不同选项数量的排版。

## 世界地图、场景提示、加载与帮助

`WorldMap` 采用由原版 800×600 底图重绘的 `map-redrawn.png`。多比例版将其放进 `8000.png` 的 1440×1080 地图区，右侧 128 像素保留飞行帧。通过原版 `ditu` 的 `set:8000 image:map` 引用读取新版图集。地图、21 个地标、人物和飞行路径按同一个 800×600 坐标系等比居中。缩放系数为窗口宽度除以 800 与窗口高度除以 600 两者中的较小值。多出的空间填纯黑，底图与黑边均不参与点击。

地标沿用原有透明区域判断，键盘选择复用悬停图，移动鼠标后移交焦点。人物的方向由飞行路径决定，四组双帧动画共用原有播放时钟。用 `pal4-vulkan-world-map-contract` 检查窗口缩放、黑边与边缘地标、键鼠切换、确认取消和四个飞行方向。

`hintWindow` 和 `minimaphintWindow` 分别使用高清九宫格边框。脚本决定文字和位置，窗口改变大小时重新计算边界，允许小地图提示出现在宽屏两侧。太平村出村主线 90100 选择御剑飞行，用 `--test-story-choice-index 1 --test-world-map-destination 18` 回放到陈州。依次检查 `story-choice.bmp`、`world-map.bmp`、`world-map-confirm.bmp`、`world-map-flight.bmp` 和到达 Q04/Q04C 后的 `frame.bmp`。

`loading` 深蓝底图向外延伸 6 dp，进度条和四帧动画保持等比。`HelpWindow` 的两栏、滚动条与关闭装饰作为一组居中。进入正文后只遮住暂停操作的分类区。用陈州城存档副本运行 `--test-help-flow`，在加载进度 0%、40%、100% 检查 `loading-start.bmp`、`loading-progress.bmp` 和 `loading-ready.bmp`，再检查 `help-topics.bmp` 与 `help-content.bmp`。自动化布局测试为 `pal4-adaptive-loading` 和 `pal4-adaptive-help`。

## 战斗主界面

行动序列靠右上，敌方信息框随内容和视口调整位置。指令盘中心横坐标为窗口宽度的 644/800。六个指令使用方正隶变简体实时排字，按字形实际边界居中，保留原有点击范围。底部每张角色卡为 207×142 dp，相邻卡片中心相距 228 dp。隐藏的卡片不占空间，一到三人均整组居中。人物名使用方正隶变简体，换人按钮使用隶书。

底边沿用高清图集的高度 92/1.8 dp。转换时从 1295×1214 的母图提取两侧角花和半个纹样，沿椭圆与菱形的对称轴拼出整段。保留两端宽高比，根据剩余宽度选取最接近原间距的整段数量。转换器生成 48、77、108、157、200 和 264 像素高的六档图，打入整版图集，运行时只显示与缩放倍率对应的一档。

运行 `pal4-adaptive-combat-state` 检查人物栏、换人按钮、底边拼接和分辨率切换，用 `pal4-adaptive-combat-layouts` 检查指令与选择列表的位置。用 `pal4-vulkan-combat-pages-contract` 验证目标选择。在遭遇战回放中追加 `--test-combat-pointer --test-combat-input-interval 10`，核对 `combat-commands.bmp`、`combat-hover.bmp`、`combat-pressed.bmp` 和 `combat-target.bmp`，再检查 `combat-inputs.jsonl` 中的战斗结果与 `scene_return`。可选 `--test-combat-speed-10x` 加快测试回放。

## 战斗中的道具、仙术和特技

以当前多比例包的 `zuoxia0.png`、`zuoxia_0.imageset` 和三张 `Combat*SelectWindow.xml` 为依据。与高清宽屏 2.0.17 逐像素核对了 3 个圆章、8 个页签各 4 态，共 35 个切片。高清贴图在 `inventory/71-submenu` 重做了常态和悬停字形。开源版的道具双字页签在所有状态统一使用隶书（构建时提供 `--lisu-font`），五行和圆章使用方正隶变简体。常态和悬停保留白描边和青绿渐变，按下、选中和禁用保留各自的颜色。

仅「恢复、辅助、攻击」的双字标签允许横向压缩。按 76×88 的最终版底板量取不含描边的字面，恢复和辅助的常态为 43×28.5，悬停为 44×30。攻击分别为 43×27 和 44×28.5。三个按钮按下、选中和禁用均为 44×26.5。字号由字高决定，宽度按各自字体的实际字面计算。对文字层使用 `scaleX`，同时把缩放系数传给 `relative-outline` 的第五个参数，使描边在显示时各方向等宽。圆章、五行页签、底板和点击区域不参与压缩。

圆章使用 `08 战斗/panel.png` 或工程的 `inventory/16-combat/draw/panel.png` 中完整的金色圆底，缺少母图时回退到指令盘中心的无字按钮。页签共用「战斗子菜单」目录中的四张无字底板。列表中心位于窗口宽度的 246.5/800，宽 313 dp，高度随分类区变化。保留原始点击范围和键盘导航，列名、消耗、数量、禁用状态和说明由战斗逻辑填入。

在八公山 M05/1 遭遇战回放中，配合 `--hidden --test-combat-inputs --test-combat-normal --test-combat-pointer` 使用 `--test-combat-selectors`。测试存档需要韩菱纱首轮行动，可用辅助道具和风系仙术。记录道具、仙术各五帧和特技两帧，返回指令盘后继续普通攻击至战斗结束。回放专用参数不影响正常游戏。另运行 `pal4-vulkan-combat-pages-contract` 核验列表高亮、圆章文字、页签字体和描边。

## 战斗结算

结算使用 `CombatEndingWindow` 的全屏根节点。按多比例版的 `ending_hint.inl`，从视口左侧留出 79 dp 作为评级区，四张卡的起点依次为 79、257、435、613 dp。卡片随结算动画依次出现，保持 178×175 dp。金钱、掉落和额外奖励面板独立水平居中。升级提示与对应角色卡水平居中，纵坐标沿用经验行。

顶部从 `ACombatEndingWindow` 提取 1921×225 的横条。左端取前 360 列，右端取最后 36 列，分别固定为 200 和 20 dp。两端随界面等比缩放，仅中段随窗口横向伸缩。中间 1525 列像素完全相同时，图集只保存 8 列。更换图案后自动保留完整中段。评级和奖励说明均为实时文字。

角色卡使用 `08 战斗/面板与边框` 的无字底图，头像通过原始图集坐标选取对应高清切片。人名和“级”用 18 dp 方正隶变简体，常规字重、纯黑字、1.7 px 白描边。“获得经验”和“升级所需”用同款 18 dp 字体，字重 500、深蓝渐变、1.25 px 白描边，仅这两个标题的文字层以中心为基准纵向缩至 88%。描边以 1600×900 为基准随字号缩放。精气神采用黑体并带浅色描边。角色等级、经验和状态条继续由结算逻辑更新。

特等至四等统一使用方正隶变简体、深棕色字和亮黄色描边。仅对 `.ending-rank-caption` 使用 44 dp 字号和 600 字重。描边宽度为字号的 2.25/84。

用 `pal4-vulkan-combat-pages-contract` 检查跨比例重排、三段接缝、四张卡的动态姓名与确认操作，用 `pal4-vulkan-combat-hints-contract` 检查四个升级提示。实机回放加入 `--test-combat-ending-hold-frames 184`，按 `ending_hold_capture` 留存入场、奖励和确认前画面，核对 `ending_enter_processed` 和 `scene_return`。

## 战斗技能与普通提示

`Combathint2Window` 使用多比例版 `duihuakuang0/skillusingblank` 的 528×176 底图，显示为 132×44 dp。保留原版 SystemBold.ttf（方正小标宋）13 dp 和淡黄色 #FBFFD8。文字行高为 20 dp，在原文字区内下移 1.6 dp，包含原文字区偏上的 1 dp 以及字面补偿 0.6 dp。仅调整文字层。

战斗事件在默认位置 (0.5, 0.15) 触发时，设纵向多出的单侧边距为 M（单位 dp），技能框中心按多比例版 `TallGameplay` 放在距顶 90 + M/2，普通提示中心在 90 + M。两者随视口变化重新定位。普通提示的九宫格按富文本宽度调整，升级提示沿用结算卡片的独立坐标。

运行 `pal4-vulkan-combat-hints-contract` 检查窗口变化、文字实际像素中心、提示切换、计时关闭和四个升级提示。八公山遭遇战中，韩菱纱首次行动时使用 `--test-combat-inputs --test-combat-normal --test-combat-first-command 4` 可依次观察“搜囊探宝”和获得物品提示。

P35 补充修复采用 `smooth.png`，保留半透明底色和修直后的斜边。以 RGBA 原始像素校验，528×176 切片的 SHA256 为 `b324503564a4e5f1d5295412f5b0ff9b215182c02234325438d1e53f2c64067f`。

## 华容道和拼图

棋盘以 600 dp 高的设计区域为基准，保留多比例版的相对偏移。遮罩铺满窗口，只取原蒙版内部颜色，防止把边缘混入的邻图放大到屏幕上。剩余步数在底板内水平、垂直居中。动态棋块、方向标记和结果印章从打包图集取图，位置和点击坐标共用棋盘的局部坐标。

华容道用关卡的 Unicode 字符和方正隶变简体常规字重，字号 42 dp。每次切换字号或字符时先测量实际字面，再按棋块中心定位。字面底色 #58A69A，笔画内部根据相邻像素覆盖率计算凸起明暗，保留字形透明度。深绿外发光 #0C3C37，偏移为零。没有整字上下渐变、投影或额外加粗。原版无自定义字体的资源包仍可使用原有位图字库。

`pal4-vulkan-puzzle-pages-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS OUT WIDTH HEIGHT` 回放六关华容道和十二关拼图，检查选中、拖动扣步、关闭、成功与步数耗尽的延时返回，并将截图保存到 OUT。

## 特殊页面、旅店和角色选择

`adaptive_special.py` 处理温度计、追踪指针、连按能量条和快速战斗。序列帧由原有时钟驱动，动态换图时也识别 Windows 原生路径。用 `pal4-adaptive-special` 检查布局与动态控件。

`adaptive_remaining.py` 处理旅店、角色选择、两页诗词和右键菜单。角色精气神沿用黑体描边，诗词使用华文行楷。构建时需要先生成战斗头像栏的无字素材。独立页面截图使用测试文案与数值，剧情触发与队伍人数变化需要另行检查。

## 主菜单的游戏设置

`PlayerSettings` 为开源版主菜单的设置页，游戏内的 `SystemSetting` 仍沿用其独立布局。仅在完整 `--adaptive-ui` 构建时启用 `adaptive_player_settings.py`，标题单页构建和旧资源包可继续使用文本箭头。设置页借用存读档卷轴、旅店按钮和买卖箭头的 13 个既有图集区域。方正隶变简体用于标题和行名，隶书用于按钮，系统字体用于值和状态。

遮罩覆盖整个视口。卷轴以可视区域中心为锚点，宽 640 dp，框体高度为 190 dp 加每行 38 dp，按 3 到 8 行限制显示高度。滚动区保留键盘和手柄焦点跟随。卷轴底纹从下往上绘制，相邻纹理重叠 3 dp 以遮住透明接缝。

运行 `pal4-vulkan-player-settings-contract GAME_DATA VERT_SPV FRAG_SPV UI_ASSETS OUT WIDTH HEIGHT`，分别对显示、音频、游戏、手柄和系统托管显示模式截图，验证按键、指针、设置草稿及应用失败后重试。桌面游戏的 `--test-title-settings` 使用独立存档目录，进入主菜单设置并切换配音，在日志目录保留 `settings-display.bmp`、`settings-audio.bmp` 和 `settings-title-test.json`。该测试会修改指定测试目录里的配音设置。
