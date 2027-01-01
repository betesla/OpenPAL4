# VK 画质与 Aither 高清图集

vk.render.quality@1 接受有签名、固定生命周期的 render/quality/{distance,output,atlas}。前两者是独立策略，各字段绑定同一包的字符串 setting，参考同级库的 aither.render_distance 和 pal4plus.graphics。声明重叠时按资源冲突处理；旧 render/display 与新 output 不可同时占用。启动时验证并在创建设备前绑定，不改变 HostPolicy 布局。显示页保存到用户目录 mod-quality.json，以策略名、来源包、签名、内容摘要与 profile 初值隔离；不写原始存档、安装目录或原玩家设置，换包/改初值后旧覆盖失效。热更修改策略需重启。

## aither.adaptive_hd 0.1.1

[Aither 原作](https://gitee.com/aitherbunny/pal4-adaptive-hd)。自行提供作者 0.1.1 已签名 zip、本机正版 ui.cpk 和受信的 PAL4 CPK Tool 命令行。Python 依赖 Pillow、cryptography。输出必须是**新目录**。

```powershell
python -B tools/mods/library/converters/adaptive_hd.py --archive $authorZip --ui $uiCpk --tool $cpkTool --out $dest
python -B tools/mods/library/converters/verify_adaptive_hd.py $dest
python -B tools/mods/build.py "$dest/aither.adaptive_hd" $package --host $hostExe --key $privateKey
```

生成前固定 ZIP SHA-256、P-256 原作者公钥、mod.sig、版本与 CPK 哈希；原始程序与原生库不运行。不要分发中间目录、游戏数据或密钥。生成的 VK 包另签；完整包需连同 store 以已有离线流块协议安装到 PC/Android 的对应私有目录，不接受 MOD 自选系统路径。可给转换命令附加 --inline 制作仅含常规图集的单文件轻量版（无独立任务、小地图和画廊图），不要同时安装两版。

按原版 imageset 名和 Image 名配对 1575 项，在字节级核实映射一致的别名后得到 1513 个唯一裁切。对作者已画好的像素仅无损复排，不生成插值冒充高清。运行时以原 atlas 相对名和矩形选取同包的新纹理页与物理矩形；保留原 Rml 逻辑尺寸、镜像、淡化和归一化命中。完整版本另走已验签的 VFS 提供 194 张任务图、11 张小地图图标、10 张画廊 PNG。验证程序逐一核对实际裁切后的 RGBA 与整图字节。

### 可选的响应式布局版（VK 0.1.2）

使用上一步 **完整** 的 VK 0.1.1 转换树和同源解包数据，不改旧包。原签名说明无 panel 设置；窗口尺寸/方向仍归 VK 与平台管理，不提供虚假分辨率选项。保留原作者与版本于 origin。仅处理声明布局和贴图，不加载 DLL、.init 或 XML 事件。

    python -B tools/mods/library/converters/adaptive_layout.py --base $dest --stock "$dest/stock" --hd "$dest/hd" --assets $rmlUi --sources tools/mods/library/sources.json --out $delta
    python -B tools/mods/library/converters/adaptive_stage.py --base $dest --delta $delta --out $assembled
    python -B tools/mods/library/converters/verify_adaptive_layout.py $assembled

$rmlUi 为游戏实际 Rml 运行目录（含 layouts，不是 stock CPK）。第一步可另用 --plan 只做 XML 和几何审计，必须另指定输出目录。第二步校验两棵树、每个使用的流块和拷贝结果，拒绝旧输出。传 --adaptive $assembled，勿混用旧版本或省略 store。独立组装必须使用相同的原始输入和已校验的布局投影；更换上游包或 Rml 结构需重新审查树摘要。

56 份变更 XML、对话宽版与 13 套新增图集，以及原 9 套中的新切片，转为 56 页、1829 条放置（其中 626 条非交互装饰、264 条带裁切）、134 个特殊裁切。9 个仅分组且无可见图片的容器只参与子节点几何。其他图继续复用原 1513 个裁切。未替换宿主专有手绘界面、重编原生脚本或强制 Android 旋转。XML 的固定框按原窄屏、宽屏和相对锚点投影；源 DLL 运行时调整、动画布局及所有极端比例视觉不保证等价，须按实测清单核对。

通用 render/quality/viewport：aspect=responsive，units=600，pages 的每行 [控件名,装饰父名或空串,矩形样点,状态贴图表,可选父裁切样点]。每个样点数组是 16 个有界数，依次为设计空间 800×600、1067×600、1334×600、800×1200 的相对父级 x,y,w,h，宽高非负。按 min(屏宽/800,屏高/600) 逆推逻辑尺寸，前两档插值，宽幅按后两档线性延伸，竖幅按首末档延伸，限制延伸量。仅装饰可声明裁切，且不接收点击。原宽屏策略 wide 与 16:9 的六值格式不变。运行时复用 Rml 控件事件与实际布局命中。不要叠加其他 viewport 提供者，允许按资源所有者显式选一。
