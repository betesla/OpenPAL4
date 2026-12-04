# 原环境 DFF 的原生 librw 渲染（2026-11-07）

原 CPK 章节环境现默认由 librw 公共 Clump::streamRead 创建原生索引资源，包括
trans、clip、clipNA、water 和 sky。角色/物件的原生 owner 继续使用既有实现。
旧展开传输和显式合成输入保留历史桥接；原流读取错误不会静默回退。
UI_world 的加载策略、CEGUI 控件及渲染器未迁移。

2026-11-08后续：[章节场景尾部](CHAPTER_SCENE_PASS.md) 已让章节实际调用共享
GameWorldScenePass::Process，并拆开268/300/284队列。下文未接整个Process的说明
属于本阶段历史；活动序列资源、章节物件所有者和完整原版帧验收仍未完成。

后续静态世界接线已加入原BSP扇区、Frame关联、环境层交错访问及帧内去重，
真实Q01环境301项入队/回调顺序严格通过。当前实现和多视角边界验证见
[世界扇区渲染](WORLD_SECTOR_RENDERING.md)；下文旧的分层资源检查不代表完整世界阶段通过。

## 分层与所有权

`SceneDffSource` 保存不可变 DFF 字节、原纹理名绑定、Atomic/材质槽到 appearance 的
映射及原队列类别。它不含 librw、GL 或窗口句柄。原包读取保留 Atomic 边界并预先
加载全部原材质纹理；共享 Scene 的展开数据仍供既有 CPU 消费者和诊断使用。
本阶段仍同时驻留原字节和 CPU 投影，不能称为零复制。

主动烘焙/修改几何的消费者应清除 `Scene::dff_source`，避免用旧原生几何覆盖修改；
材质/UV 动态状态仍通过独立 DrawAppearance 提交，不修改原流。

`NativeSceneResource` 独立持有实际 Clump、原 Frame 层级及纹理引用。读取期间借用
可写流副本和有作用域的字典/回调，恢复 sampler，移除临时字典的借用引用。
原 BinMesh 保留材质槽身份；每个 mesh 对应原 appearance，不再跨 Atomic 按材质合并。
提交使用原 prepend Atomic 顺序，并让公共 GL3 管线负责索引 instancing 和 drawInst。
自定义材质 shader 只负责原游戏已有的颜色/UV/lightmap 专门化，没有另写几何驱动。

没有 PRELIT 数组的静态环境在此材质专门化中使用白色基底；librw 默认光照 shader
的缺失色属性仍为黑色，没有修改通用默认值。完整原动态灯光范围尚未验收。

## 共享队列与场景阶段

`pal4_geometry_queue_order` 链接现有原游戏 `RwGeometryPlugin`，以受限记录适配器调用
原 SortAtomicGeometries/比较/回调/清空逻辑，保留大队列的非稳定同距顺序。
65FCF0 的数值距离部分被提取为同一共享函数，PC 原接口继续调用它；后端没有另一份
stable_sort 或私有 RenderWare 排序实现。该模块及 SceneRenderQueue 不依赖 GL/SDL。

`SceneRenderQueue` 只暴露距离和绘制命令。延迟命令保留真实 Clump、纹理、shader
及设备 lease，原 renderer 先销毁也不悬空；设备 lease 保留至帧 Clear，供调用者
完成 capture/endFrame/present。Flush 拒绝重入，回调抛错时不重放余下命令。
ChapterSceneRenderer 在正常帧尾和异常清理中均清空队列。

实际章节先提交 world 及环境直接部分，透明环境暂存；角色之后通过已有
GameWorldScenePass 的 Secondary/Primary Clump 包装器提交 sky/water，再排空跨层
环境队列，最后进入 effects/UI。本轮没有为尚未接通的 arena sequence 伪造空回调，
也没有宣称整个 GameWorldScenePass::Process 已接通。

water 现按原第四项 world.flr 模式准备，从原 CPK 读取 DFF/UVA；Q01 有18个 Atomic、
20个材质 draw、4个 UV 动画 draw。sky 保持直接提交；trans/clip/clipNA 使用环境队列。
原压缩 alpha 分类沿用 PC 适配策略，含内容全不透明的 BC2/BC3。

## 当前验收

证据根目录：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

- `native-environment-production/`：实际默认生产路径固定 Q01 整帧，clip3646、
  clipNA100、water18、sky3 个原生 Atomic，与 held 原版对象数相同。
- 同一冻结原版第二次捕获、同一相机/姿态，无配准：RGB MAE 从迁移前
  1.3633958333333334 降到 **0.4278784722222222**（0–255），约降低68.6%。
  original-pair.png 和 original-absolute-rgb-difference.png 都已保存；仍不全同。
- `native-environment-regression/validation.json`：既有22项加实际章节资源集成1项，
  共23项通过。章节三张输出与当前生产探针逐字节一致；未放宽图像阈值。
- `native-environment-tail-resources/resources.jsonl`：六个场景的10份原 Clump，
  实际绘制、替换失败保留旧像素、renderer 先释放后的延迟绘制、8类资源计数通过。
  最初借用Q01相机时六份其他场景资源不可见，不能据此证明可见像素；最终加强版
  `native-environment-visible-resources/` 对非Q01使用明确的诊断正交相机、关闭该诊断
  的面剔除，并强制10份均有非背景像素。20组替换/延迟释放比较全同，均有配对/差异图。
  这是原资源/生命周期合同；诊断相机不算各场景原版视角验收。
- `native-environment-cpu-contracts.json`：现有 geometry plugin 测试、队列顺序/lease/
  重入/异常清理合同通过；CPU 动态依赖无 GL/SDL。
- `native-environment-shadow-comparison/`：原版六个阴影阶段 RGB 全同，无遮罩或矩阵注入。
- `native-environment-additional-runs/runs.json`：Linux实际菜单、新游戏至Q01/N01通过。
- `android-native-environment-package.json`、`android-native-environment-context/`：无资产
  x86_64 APK 安装读回一致，无 Windows 二进制；实际菜单新游戏至N01，同PID EGL1→2
  后暂停像素/状态相同，真实重建渲染恰好单步一帧。配对图与绝对RGB差异已保存。
- `switch-native-environment-syntax/audit.json`：12个新增/受影响源通过devkitA64纯语法
  检查；未请求目标文件或应用输出，检查前后无ELF/NRO。这不等于Switch应用链接/真机通过。

最终机器可读汇总为 `native-environment-integration-audit.json`，含源码哈希及上述证据。

固定Q01本机中位数：CPU提交3.313256 ms、GPU0.312832 ms。这比全展开诊断更轻，
但提交开销仍高于旧的错误合并路径；没有拿它外推 Switch 60帧。后续真机性能门槛
须使用有效的同路径PC/Switch采样标定，本轮没有编译应用ELF/NRO或部署Switch。

## 尚未验收的部分

后续检查点已接通共享8450环境距离回调/材质淡出与视锥候选，详见
[ENVIRONMENT_DISTANCE.md](ENVIRONMENT_DISTANCE.md)。原始数值与本帧参与绘制的
材质已完成限定对照；较早帧历史状态、全部入队候选顺序仍未验收，不能仅凭
复用排序器宣称每帧原队列全部相同。
后续已补齐全部材质槽/原顶点分类与加载时固定队列绑定，受控GPU及实际Q01静态
标志通过，见 [GEOMETRY_ALPHA.md](GEOMETRY_ALPHA.md)。任意资产的纹理分类、
每帧候选顺序、动态灯光及其他场景原视角仍需严格验证。
arena sequence、角色队列间完整时序、原世界地面阴影、动画数值、非空怪物/战斗与
完整第一章仍开放。BOX查询提案未扩展，UI不在迁移范围。
ARM64手机GPU、Switch真机以及Apple工程/设备验证尚未完成；Apple按用户安排延期。
