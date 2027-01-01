# VK 实时方向光与一次反弹

安装独立画质包时声明 `requires.capabilities: ["vk.render.sun@1"]`，并把签名的 UTF-8 JSON 映射到 `render/light/sun`。见 [demo.sun](demo.sun/mod.json) 和[灯光文档](demo.sun/content/lighting.json)。这个契约描述光照，不暴露 Vulkan 句柄或场景地址，也不要求作者在不同平台编译插件。硬件能否执行每条光路由玩家端决定。没有提供者或模式为 `off` 时不增加光照绘制。

| 字段 | 语义 |
| --- | --- |
| `format`、`mode` | 格式 1。`query` 请求硬件射线；`raster` 使用无光追路径；`off` 关闭。 |
| `toLight`、`color` | 指向光源的非零三维世界向量；RGB 各 0–4。 |
| `strength`、`shadow` | 强度与遮蔽系数，0–1。 |
| `bias`、`distance` | 世界空间自相交偏移 0.001–100；最远距离大于 2 倍偏移且不超过 10⁷。 |
| `dynamicTriangles` | 每帧最多 65,536 个动态三角形，0 关闭。只采集实际提交且预算内的几何，优先保留变形角色。 |
| `reflection`、`roughness`、`indirect` | 反射、粗糙度与一次间接光权重，均为 0–1。反射与间接光默认关闭，不产生二次绘制。 |
| `bounceDistance`、`sky` | 二次射线距离及天空/环境近似色，与主距离、颜色采用同样的范围。 |
| `audit` | 布尔值，默认关闭。只在功能验收时启用 GPU 计数，性能对照须关闭。 |

单文档上限 4096 字节；未知字段、错误形状、越界值和未声明契约均应拒绝。配置随当前挂载代次更新。新设备扩展须在创建设备时协商；原来未申请的硬件能力不能通过一次热重载打开。未建立二次光材质表的地图需要重载。画质设置不写入玩家偏好或存档。

## 实现边界

保留原 BSP 材质，利用深度相等的附加绘制对不透明场景做方向光遮挡，反射与漫反射间接光合并为另一层。命中材质用每个三角形的法线、三点代表色及重心权重近似，不是完整材质重着色。动态物体使用提交时的姿势与变换；当前接收面不包括所有透明物、角色和离屏画面。动态遮罩、可见性和缺失几何会影响结果。无硬件支持时降级不计入硬件验收。

## 实测流程

1. 先运行 `pal4_mod_directional_file_tests`、`pal4-vulkan-surface-gpu-test`、`pal4-vulkan-ray-geometry-test`、`pal4-vulkan-ray-casters-test`、`pal4-mod-directional-test`。最后一个需要同时验证射线和光栅 SPIR-V。单元测试不等于实际渲染。
2. 使用封存的 `pal4_mod` 和解包后的 SDK 执行 `python -B tools/mods/render/sun_replay.py build --host <host> --base <官方包目录> --sdk <SDK/tools> --key <开发密钥> --out <新目录>`。自动派生开启计数的 `query`、`raster` 以及 `off` 三份独立配置；不改源工程。
3. [PC](../ports/p10/replay.py) 和 [Android](../ports/android_game/README.md) 分别从同一私有 DAT、固定种子和相同签名包运行 M01 路线，另跑只启用基础包的对照。PC 读取本次进程 stderr；模拟器仅采用本次启动时间和玩家 PID 过滤后的日志。
4. `python -B tools/mods/render/sun_replay.py verify --profile <配置> --result <本轮回放> --stock <原版配置> --baseline <原版回放> --platform windows --tier query --expect ray --require-actors`。先校验锁、原档、战斗与回场，再检查有实际绘制、查询、命中和二次可见性查询；角色命中单独判断。降级设备使用 `--platform android --tier query --expect raster`，不加 `--require-actors`。
5. 计数只在部分帧槽回收时采样，`sampledTotals` 不代表整场帧率或累计射线。功能、画面对照、稳定帧耗时、显存占用与不同设备回退分别记录。只初始化设备或成功构建加速结构不能证明执行过光追。

## 移动点灯对反射的响应

同一配置同时启用方向光反射或间接光与 `render/light/points` 时，硬件二次射线的真实命中点额外计算最多四个已选点灯的距离、法线和颜色贡献，并对声明阴影的点灯发一条到光源为止的可见性射线；这是单样本近似，不保证面积灯半影或完整材质等价。方向光关闭、未启用反射/间接、或无点灯时不增加此部分，未安装画质包的原始路径不受影响。

无光追设备使用同一包：在反射分量上叠加点灯的解析镜面亮斑，并使用已有的动态椭球近似遮挡。它**不是**场景几何的真实反射或真实射线命中，该近似需要方向光的 `dynamicTriangles` 大于零并且当帧采集到合格动态物体；最多使用既有八个椭球（其中物件最多三个），静态建筑不由这一路径遮挡。一次间接光的光栅降级仍是环境近似，不应称为动态 GI。

开启 audit 后，bounce 报告包含 `bouncePointLights`、`bouncePointQueries`、`bouncePointOccluded`、`bouncePointDynamic`、`bouncePointContributions` 和 `bounceProxyOcclusions`。query 的 Queries、Occluded、Dynamic 分别是实际二次点灯遮挡射线、遮挡命中和动态实例命中；raster 的射线计数保持零，`bounceProxyOcclusions` 是解析遮挡测试，不是光追。

主代理完成真实回放后可用 `python -B tools/mods/render/check_bounce_lamps.py <本轮 stderr 或已隔离设备日志> --mode query --require-occlusion`，无硬件时改 `--mode raster`。计数通过仅说明对应采样路径产生贡献/遮挡，必须另用同一场景、机位和时间控制移动灯与遮挡物，检查图像差异、GPU 帧耗时与内存；不能把不同角度的采样汇总当成严格配对，也不能把零射线路径称为硬件光追。
