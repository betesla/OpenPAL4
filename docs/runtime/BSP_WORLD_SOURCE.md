# 原始 BSP 数据所有权

`ReadBspScene` 从原 CPK 的内存成员读取世界时，将原分区结构保存在
`Scene::bsp_source`。对象以 `shared_ptr<const BspWorldSource>` 发布，不借用
输入字节或 GPU 对象；旧的合成/扁平场景默认没有原始 BSP 来源。

保留的数据包括 world 格式、材质数、逆原点、边界、根节点，plane 的左右
孩子和重叠分界，sector 的紧边界、材质窗口、原顶点/三角形、打包法线、颜色、
各层 UV，以及原 collision plugin 的树、flags 和 entry map。空 sector 不因
world 声明了法线/颜色而虚构数组。sector 的紧边界不是 SDK 派生的 loose box。

渲染网格直接从保留的 sector 数据生成，维持原有材质首次遇到的分组顺序。
`firstDraw/drawCount` 对应实际 `Scene::draws`，不是闲置的另一套模型。
BSP 与 DFF 共用 `rw_collision_stream.h` 读取现有 3.7.0.2 collision stream，
原有线段查询行为未改。源数据和展开网格计入既有场景内存预算。

## 验证

工具在 `../ports/tools/bsp_source_probe/`：

- `pal4_bsp_source_unit` 覆盖输入释放后的所有权、左右顺序、重叠分界、空叶、
  collision 缺省、实际 draw 范围和截断/错误计数。
- `pal4_bsp_source_contract` 走真实 ArenaSource/原 CPK 加载，导出测试专用
  BSP 和无指针、无 padding 的 BSPMETA1 报告。生产运行不消费这些导出物。
- `pal4_bsp_sdk_source` 是仅验证的 Win32 匹配 SDK oracle，读取同一原始 BSP，
  枚举实际 SDK 结构。其空纹理回调只用于结构验证，不表示图像验收。

2026-11-07 对照：Q01/Q01（83 plane、84 sector、19764 triangle）、
Q01/N01（11、12、6332）、主菜单 ZJM（7、8、5880）的报告逐字节一致，
包含共 47 棵 collision tree。证据在
`H:/PAL4/artifacts/librw-bsp-source-20261107/source-comparison.json`。
这不表示所有游戏场景格式均已验收。

后续原材质名修正将资源验证扩展到 Q01Y、N02、N02Y，缺失纹理的原版材质
分支又接通 N03/N03Y；具体证据和验证边界见
[原始世界加载](ORIGINAL_WORLD_LOADING.md)。

本轮还复核既有 21 项 SDL 图形契约、32 组 SDL/EGL 遮罩和 12 组独立
D3D9 纹理处理图像；后两组逐字节一致。Q01 生产输出与修改前逐字节相同，
对实际原版参考帧的 RGB MAE 仍为 1.6097159722。Linux 实际菜单/新游戏烟测、
Android x86_64/ARM64 编译通过。完整步骤、源码/二进制身份和平台检查汇总于
`H:/PAL4/artifacts/librw-bsp-source-20261107/integration-audit.json`。

## 边界

本模块只保留原资源结构；限定 BOX 查询与候选遍历现在由独立 rw_box_compat 模块提供，
不在资源解析器内实现投影。实现与 SDK 对照见 [SHADOW_BOX_ORACLE.md](SHADOW_BOX_ORACLE.md)。
阴影盒查询扩展仍以单独提案为准；不能把结构对照通过当作查询或原版阴影验收。
完整 CameraRenderObject / GameResourceManager 激活、地面投影与原版整帧比较
仍待完成，ActorResourceFrame 的生产阴影拒绝门保持。
