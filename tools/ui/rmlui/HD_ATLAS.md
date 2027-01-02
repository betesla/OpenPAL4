# 高清 UI 图集与独立文字层

`pack_hd_ui.py` 是转换后的可选发布步骤。输入为同一版原始 UI 导出目录、
项目完整 RmlUi 转换产物和用户本地的 2.0.7 制作包。不修改 CPK、工程美术或已安装游戏。
需要 Python 3.11+ 和本目录 requirements.txt。不要把原始素材、生成图集和字体提交到源码库。

```powershell
python tools/ui/rmlui/pack_hd_ui.py --original $original --assets $converted --kit $zip --output $newUi
```

`$newUi` 必须不存在。结果已经是包含 deployment.json 的运行时 UI 目录，
可作为 DataMaker 的 `-PreparedHdUi`，对应游戏下的 `mods/openpal4/gamedatas/ui/`。
不要再按散图运行 deploy_runtime_assets.py。只配合支持 atlas.txt 的新版程序使用；
新版程序仍可读原散图包。切换包时应整体切换目录，不能叠加到旧目录。

## 导入边界

- 只取制作包的数据，不执行脚本。按原版 imageset 名和 image 名精确匹配；
  图集实体文件名、序号和译文都不是控件标识。保留原逻辑尺寸、控件范围和序列。
- 01 高清部件绑定到项目已有实时文字的状态图或空白题牌，按布局、控件和状态定位。
  小地图指北字由父层绘制，选项勾由项目单独绘制。按钮只改 img 的 src，不改文字、
  字体、选中标记、前景及输入。**不把 02 中文参考或译图烘进新皮肤**。
  保留现有 RML 文案并不等于实现语言切换；译文、字体覆盖及长字符串排版另行处理。
- 08 无字图集并非每块都是无字美术。原资源键只引入项目 text_free_sprite_reviews.json
  中源像素摘要匹配、尺寸比例兼容、非空的对应切片。源图审查不能代替新图视觉验收。
  纯文字、合成控件、未匹配布局等保留项目原有路径，不根据中文名称猜测替换。
- manifest.json 的 texture_atlas 列出页、实际绑定 live_bindings、无字图键 reviewed_art、
  原项目保留项 retained 和暂未绑定的编号资源键 unbound_labels。原 sprite-map 的
  file 和 project_images.file 为逻辑名，原图哈希仅作来源记录，物理文件按 deployment.json 校验。

### 新增图集与自适应框

`hd_frames.py` 使用逐页白名单绑定制作包新增资源，不导入其 16:9 布局。
7 套外框各有四角和四边，左右边统一来自 Abiaoti40。四角按 600 高设计坐标锚定，
边条只沿长度延伸；两种画卷页面共享一套，额外的 olInfo 复用读档空牌。
播放页将整幅空心框切成八块，不铺满影片；战斗条固定两端，奖励栏分上中下，
小地图和提示框沿用项目的八片或九片控件。商店底边去掉重复预留的透明尾部。
战斗结算上沿挂在原评级控件内，随其动画显隐，宽度取视口而不是评级控件宽度。
ProgressWindow 使用原版指定的左右端、轨道与明暗分段；点亮段由 SetProgress
设置的宽度裁剪，绝对定位子图必须强制裁剪（clip:always）。
只移除旧装饰图，不删除承载按钮、标题和标签的控件；新装饰不接收点击。
主菜单设置/画卷仍共用原按钮和条件显示的右下角，沿用项目高清标志。

新增资源以 `texture_atlas.frame_bindings` 追踪，`live_sources` 从新增无字状态键
指回项目原逻辑键。原键被保留作兼容回退不代表旧装饰仍在绘制。
世界地图不是框，不能将 16:9 底图直接覆盖 4:3 地图而不调整标记坐标；
PanelPrize_frame 小图不覆盖现有高清金色九片。滚动条、滑块等内部控件不按名字猜测绑定。

盘点时不要只比较转换器导出的 imagesets 子集。使用相同版本的原始 ui.cpk：

```powershell
& $exporter $cpk --list-entries | Set-Content -Encoding utf8 $entries
& $exporter $cpk $allDefinitions imagesets fonts portrait
python tools/ui/rmlui/audit_hd_atlases.py --kit $zip --original $allDefinitions --entries $entries --ui $newUi --output $audit
```

输出 textures.csv 全部贴图清单、new-slices.csv 新增键与制作包布局引用、
实际项目绑定和物理页。无直接引用不等同于无动态用途。该审计不判定是否人工重绘。

## 运行时

`sprites/atlas.txt` 为 ASCII TSV，每行：逻辑名、页路径、x、y、像素宽、像素高、
逻辑宽、逻辑高。按使用场景分组，主菜单首屏与后续状态分开；不旋转、不裁透明边，
外围复制 1 像素供双线性采样。每页为无压缩 32 位 TGA，单边至多 4096。
同组相同 RGBA 去重。发布前重新读回每块校验像素。

VK 和 D3D9 的普通纹理句柄共享同页 GPU 纹理，以逻辑尺寸布局、按子矩形映射 UV；
最后一个引用释放时销毁页。仅无歧义的非文字原图裁剪可通过 pal4-ui: 别名复用，
镜像反转 U；特殊渐隐、存档、未命中别名仍走原图读取。工具栏在 CPU 混合四态，
每个图标的四帧放在同一页，加载时读取一次，再复用现有过渡逻辑。

## 验证

- `python -m unittest discover -s game/tests/rmlui -p "test_*.py"`
- `python -m unittest discover -s tools/portable -p test_pal4_data_package.py`
- 构建运行 `pal4-rmlui-state-image-tests`，检查图集索引、共享与释放、镜像 UV、
  越界拒绝、工具栏裁剪和旧包。实际资源另做 VK 回读，比较首屏文件打开数、
  字节数和文字变化。减少打开次数不等于减少字节数或证明帧率提升。
- PC VK 在 4:3、16:9、21:9 下逐页检查。对照同一输入的未换肤版具名控件框、
  显隐与按钮命中；仙术/特技等重叠状态分别显示复测。给 CombatMessageWindow
  填入消息，ProgressWindow 对比 0%、65%、100% 的 GPU 回读，空布局不能证明有效。
  在隔离档运行 `game/ports/windows_vulkan/run_title_suite.ps1` 和实际战斗，
  分别检查胜利字样、评级、回到场景三个阶段，不以静态页面代替流程测试。
