# 原动态字体度量转换

此独立开发工具直接读取原 `.font` 指定的字体文件和字号，输出字形推进宽度、右侧图像边界、字体行距及基线。它不读取截图、不调用 CEGUI，也不写游戏规则。生成文件属于本机原资源转换产物，不入库或随开源代码分发。

CEGUIBase 的 FreeType 初始化指令 `0x101073a7..0x101073b9` 写入版本 2.3.1。原字形加载使用 `FT_LOAD_RENDER`；默认构建配置和推进值须保留。原 `Image::setHorzScaling` (`0x100be0f0..0x100be133`) 对宽度、偏移加 0.5 后向零截断，对负 bearing 使用 `floor` 会改变结果。原 `Font::getTextExtent` (`0x100b3a10`) 比较累计推进与最右图像边界，两者不是同一个值。以上 DLL 地址用于本机版本研究定位，不是游戏运行时地址依赖。

工具构建使用官方、哈希固定的 FreeType 2.3.1 源码；它只链接到此独立可执行文件。游戏和 RmlUi 继续使用现代 FreeType，不引入旧 CEGUI 或历史字体引擎运行时。生成的普通值由 portable `SourceFontMetrics` 解析与测量，RmlUi 富文本视图按原推进位置绘制字符。旧资源目录没有度量目录时保留此前路径；字体度量精确验收必须使用带度量的资源目录。

```powershell
cmake -S tools/ui/rmlui/font_metrics -B H:/PAL4/objs/rmlui-migration/font-metrics-build -G 'Visual Studio 17 2022' -A Win32
cmake --build H:/PAL4/objs/rmlui-migration/font-metrics-build --config Release --parallel 4
python tools/ui/rmlui/convert_ui.py --source H:/PAL4/objs/rmlui-migration/original --output NEW_ASSET_DIRECTORY --font-metrics-tool H:/PAL4/objs/rmlui-migration/font-metrics-build/Release/pal4-rmlui-font-metrics.exe
```

可以设置 `FETCHCONTENT_SOURCE_DIR_PAL4_METRICS_FREETYPE` 复用已核对的源码缓存；默认下载压缩包 SHA256 为 `0464e7086819730eb618c04fda2de496b542f5a2a488ae146afe5829f1b7eb82`。源码许可保留在依赖源码内，若分发工具或依赖须一并遵守其许可。此构建独立于主游戏，不要在主构建执行期间改动其 CMake 配置。

转换器为每个动态字体保存 `metrics_file`、`metrics_sha256`，XML 保存原字体 SHA256；`font-metrics.txt` 将字体名和源字号映射到度量文件。失败的字形按原加载行为不创建映射，并记录为 `UnavailableGlyph`，不能虚构替代宽度。高分辨率使用设计像素度量，现代字形绘制质量仍需平台与分辨率实测。

浮点字段使用 `max_digits10` 输出，保留源 `float` 的往返精度。`LineSpacing` 是行距，不是最大字形高度；`Baseline` 由源字体 ascender、units-per-em 和 y-ppem 得出，供叠加文字绘制使用。解析器继续接受没有 `Baseline` 的旧版本1文件，后端在此情况下保留字体基线回退；新增字段不改变字形推进或文本命中规则。更换导出器后应生成新资源目录，保留历史验收对应的资源与哈希。

`verify_source_font_metrics.py --assets ASSETS --oracle NATIVE_FONT_METRICS_JSON --output NEW_REPORT_JSON` 以原DLL单/双字度量验证转换结果与来源哈希。2026-11-08 的 `font-research/source-font-verification.json` 对 `dialog_simsun` 原字号20（实际 `kai.ttf`）95个ASCII字符的190个宽度值全部吻合；不能外推为完整Unicode字体、字体栅格像素或所有页面等价。完整字形已导出，但其余字形尚未逐个与DLL验收。
