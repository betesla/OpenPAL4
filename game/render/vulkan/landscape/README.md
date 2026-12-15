# VK 版：可替换的场景环境

这是 Windows VK 版的一种静态世界来源，不是另一个可执行程序。入口为
`pal4-windows-vulkan --landscape <file.p4land>`。沿用玩家的 SDL 窗口、librw 相机同步、
Vulkan Host、RenderDevice、SceneWorldRenderer、深度附件和呈现。未指定该参数时仍加载
原 BSP/DFF。没有修改原地图包、存档、移动、碰撞或剧情。

## 接入边界

* `landscape::CreateWorld` 只在设备空闲时解包、上传并构造同一个
  `VulkanSceneWorldRenderer` 的环境分支。加载阶段生成纹理 mip 链，一次性提交；顶点、
  索引和贴图常驻 GPU。先销毁世界，再销毁平台。不是每帧重读 Blender 文件。
* 帧顺序为 `device.setCamera` → `landscape::Prepare(world)` → `device.beginFrame`
  → `world.Render` → `endFrame/present`。Prepare 在主帧外使用游戏的 RenderTexture，
  将同一帧的风、飞沫、流速用于日光深度和水平反射。不能在主 render pass 里切换目标。
* `Prepare` 在首次使用时以 1.25 秒的固定姿态生成 1024² 的天顶遮挡图，生命周期
  跟随静态世界；风动树影仍每帧重算。每帧顺序：4096² 反射阴影图 → 768×224
  世界空间光照探针图集 → 1280×720 平面反射 →
  相机深度 → 天空及不透明物 → 复制不透明辐亮度后绘制水体。探针、反射、河床、流体使用
  `VulkanRenderTexture::Storage::linear16`（RGBA16F），不经过游戏的 RGBA8 快照
  读回接口。相机深度及两个主景目标按同一比例渲染：单轴采样倍率不大于 1.5，
  额外采样至多到 2880×1620；更高输出不降采样。1920×1080 输出对应 2880×1620。
  改变窗口大小后重新分配目标并更新采样绑定。
* 相机深度 RG 编码 0–128 米的距离，BA 编码 (1−投影深度) 的四次方根，
  与不透明绘制使用同一叶片裁剪和风动画。`daylight.glsl` 用它做 16 点半球接触
  遮蔽，叠加离线局部遮蔽、漫反射反弹、接触硬化软阴影、双面叶片透光、
  扫描法线、粗糙度、石面三向投影、湿润和苔藓覆盖。直射、透光和天光分开计算，不为单个树种添加自发光。
* `creek.glsl` 读取河床 HDR 颜色和对应视距（A），在同帧深度下计算水层厚度、
  吸收、屏幕空间折射、水平反射（Z=0）以及瀑底局部水雾。流体阶段用日光深度代替
  材质微表面绑定。入水光程和焦散只调制直射光；泡沫、水滴、水雾都取光照，
  倒影不再次按水面阴影压暗，水面高光由扰动法线与光源、观察方向共同决定。透明物按包中水面、水帘、泡沫和飞沫
  顺序混合，不是任意交叉表面的逐像素排序。折射不是硬件光追。
* `world.Render` 的合成阶段在主帧执行线性空间抗锯齿、有限距离的 36 步带阴影
  散射、色调映射和可选的清亮调色（`resolve.glsl`、`aerial.glsl`、`composite.frag`），
  同时写回不透明环境深度。这里的 HDR 指内部光照，不要求 HDR 显示器。
  `FrameOptions` 可以关闭风格调色或指定对照截图的动画时间，不改变美术相机。
  原有 actor 队列在环境之后绘制，不在环境的反射、阴影或后处理内。
* 验收入口使用美术相机，不进入存档、战斗或章节脚本。这里验证的是同一提交路径下的
  环境画面，不能推算完整章节帧率。它没有将样板的米制坐标强行替换到原 Q01 的
  BSP 单位中；新关卡需完成坐标配准和碰撞/地面查询才能用于角色游玩。

## 直射、天光和反弹光

* `FrameOptions::lighting` 在 `Prepare` 时锁定。光向用指向太阳的单位向量 XY 分量；
  Z 取正根。日光、探针、反射、水体和散射全部使用这一份参数。切换光向不需要
  替换模型或重烘焙。02 包原烘焙方向由 `tools/q01/export_landscape.py` 的 SUN
  和 `daylight.glsl` 的参考光向共同定义；偏离该方向时衰减旧烘焙，并在实时阴影
  范围外逐步退回环境可见性，避免出现两组方向不一致的投影。
* `sun.glsl`：在约 36 米宽的固定光源视锥内，反射阴影图 RG 编码深度，B 用
  RGB332 存平方根反照率，A 用两个 4 位分量存朝光半球法线。目标必须保留
  RGBA，不能用采样时强制 A=1 的 RGB 视图。`shadows.glsl` 按遮挡物和接收面间距
  选择半影半径。每个采样点先比较后插值；反射和多层水体走较小的固定滤波核。
* `probes.frag`：48×56×32 个探针，间距 0.5 米，固定在场景而非相机上。每帧从
  反射阴影图积分 96 个投影面积样本。图集左右两半存 RGB 能量与方向一阶矩，
  能量半区 A 另存 32 个向上半球方向估算的可见天光。`indirect.glsl` 跨切片插值
  后用法线估算漫反射。烘焙项和实时宽范围项混合，而非把两次直接光相加。
* 限制：天顶图只有最上层高度，不能完整描述洞穴或多层屋顶。反射阴影图只看见
  受日照的首层表面，不追踪二次遮挡射线；薄壁附近可能漏光。此处是一跳漫反射
  的近似，不是硬件光追或全场景多次反弹。

## 制作和验证

使用包含真实网格、三台相机和水体顶点属性的 **LOD 资产场景**，不是 Cycles 静帧工程。
将与 Blender Python ABI 对应的 `embreex` 安装到专用依赖目录，运行：

```powershell
# $blenderPython 为与 Blender 同一套环境的 python.exe，$deps 包含 embreex
$env:PYTHONPATH=$deps
& $blenderPython -B tools/q01/test_landscape_bounce.py
& $blender --background --factory-startup --disable-autoexec -t 2 --python-exit-code 1 --python tools/q01/test_landscape_export.py
& $blender --background --factory-startup --disable-autoexec -t 4 $lodBlend --python-exit-code 1 --python tools/q01/export_landscape.py -- $out --deps $deps --samples 16 --bounce 14
cmake --build $build --config Release --target pal4-windows-vulkan pal4-landscape-package-test -j6
ctest --test-dir $build -C Release -R '^pal4_landscape_package$' --output-on-failure
& $player --data $gameData --width 1920 --height 1080 --uncapped --landscape $out
```

交互：1/2/3 切换机位，右键拖动，WASD 移动，Q/E 升降，Esc 退出。
L 循环溪谷侧光、高照、逆侧光和上一版光向；B 切换实时反弹，保留天空遮挡与包内
烘焙；G 切换原色/清亮。空格在动画时间 1.25 秒和实时播放之间切换，便于原位对照。
自动回归另传 `--hidden --landscape-frames 1800 --logs <私有目录> --save-root <空目录>`。
每个机位先以 1.25 秒的固定动画时间输出清亮版 `landscape-N.bmp` 和原色版
`landscape-base-N.bmp`，二者只切换颜色变换。另输出 `high-`、`cross-`、`matched-`
三种不同方向、`baked-` 关闭实时反弹的对照片，共 18 张。用
`python tools/q01/check_landscape_lighting.py <日志目录> [--repeat <重复运行目录>]`
检查开关是否生效。相同构建和设备的重复目录可用于固定时刻逐像素比较。
计时阶段动画继续按墙钟播放，并沿相机侧向往返移动 ±0.12 米。
测试计时分摊到三个机位，排除每个机位的静态截图与 45 帧预热，采样包括
帧提交和 present 的连续墙钟间隔。记录 P95、P99 以及超过 1000/60 毫秒的帧数；
GPU 时间只有对应样本数非零才有效。
可见自动测试仍需先枚举当前 3840×2160 显示器并按仓库要求选屏。

## P4LAND01 / P4LAND02

小端。8 字节 magic 后跟顶点、索引、批次、贴图和机位数量（各 uint32），依次存放
`View[]`、`Draw[]`、`Vertex[]`、uint32 索引和若干宽高 uint32 + RGBA8 字节。
结构和大小见 `package.h`。坐标为米、Z 向上；相机用世界前向和水平半视角正切。
两版顶点均为 40 字节。颜色为线性归一化，光照字节 R 均为局部可见性。

* 01（默认 `--bounce 0`）：光照 G 为太阳可见性，关闭附加的微表面贴图和间接照明。
* 02（`--bounce N`，N=1..256，同时要求 `--samples` 为正）：在五个数量后、
  机位前增加两个 uint32 贴图索引（岩石细节颜色和切线法线）。需要包含
  `mossy_rock | Diffuse` 和 `Rill | surface normal` 的资产工程。不透明物的
  太阳可见性移到 tint.a，光照 GBA 为一次间接光 RGB 的平方根；透明物保留原始 alpha。
  `landscape_bounce.py` 用 Embree 在静态接收点做余弦加权半球采样和二次日光遮挡测试；
  叶片按平均反照率参与反射，不作为接收点。该数据不含接收面反照率，和实时直接光、
  每帧重建的光照探针分开。仅烘焙数据本身依赖导出时的布局与光向。

贴图约定为颜色的近似
gamma 2.2 编码及切线空间 OpenGL 法线，水流贴图是线性数据。Blender 的字节型
sRGB 颜色图已编码，导出时不能重复编码。法线图的 A 通道可存同尺寸线性粗糙度。
资源上限 1 GiB、600 万顶点、1800 万索引。材质变体：2/1 为浅滩实体溪石；
3/1 使用高度图推导树皮法线；4/1、4/2、4/3 分别为旧版红枫、松针和手工地被；
4/4 为独立着色的掌状枫叶，4/5 为根部固定的石菖蒲（UV.y 为叶片弧长比例），4/6 为藤叶。
材质种类 0 普通、1 岩石、2 河床、3 树皮、4 叶簇、5 落叶、6 水面、7 水帘、
8 泡沫、9 飞沫。当前导出器针对本次青鸾峰样板的材质命名、Mesh 与 Current/WaterLight
属性，不是通用 Blender 节点编译器。
