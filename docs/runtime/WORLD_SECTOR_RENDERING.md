# librw 世界扇区与环境提交

2026-11-07。在[公开SDK/原进程观察](WORLD_SECTOR_INTEGRATION.md)基础上，
世界扇区索引和环境交错提交已接入ChapterSceneRenderer生产路径。
原实际Q01队列的301个候选、距离键、输入顺序与全部回调顺序严格一致；此前
10处差异已消除。此结论只覆盖该环境队列，不代表完整世界阶段或第一章验收。

## 接口与所有权

上层通过平台中立 `SceneWorldRenderer` 和 `SceneWorldLayer`提交外观与队列。
`RenderBackend::createSceneWorld`绑定BSP renderer和按实际加载顺序提供的环境
renderer。原始BSP章节要求后端提供此能力；无BSP的合成夹具继续使用独立Scene接口。
上层不包含rw、GL、EGL、SDK地址或窗口句柄。

librw后端将世界与环境的Impl保存为共享不可变快照；调用方之后Build或销毁单独
renderer，不会把已经绑定的世界切换到另一份资源。世界绑定和延迟命令分别持有
所需资源，外部队列还保留device lease。最后一个资源必须在设备正常停止前退场。
不同设备、重复环境资源、共享根Frame、损坏拓扑和错误sector draw范围均拒绝。

`sector_tree.*`是图形所有者内的BSP索引，复用既有BspWorldSource、librw相机和
Frame/Atomic资源。它不读取SDK布局或原进程，不消费Python/SDK导出的顺序文件，
没有重写GL3几何实例化、shader或整个RenderWare世界库。

## 关联与绘制

绑定使实际librw根Frame进入脏列表，按库的脏根、Frame子节点和附属对象顺序建立
空间关联。扇区成员遵循prepend关联语义；不能将Clump列表或输入层排序当成这一
同步顺序。SDK公开子节点枚举证明RwFrameAddChild不按添加顺序append；首次失败
是关联注册时序的缺口，不是相同距离的排序规则错误。

扇区边界由原平面leftValue/rightValue与父分区推导，保留重叠。相机选择由远到近
或由近到远的世界属性；坐标恰等于分界时归入近侧左分支，再按所选方向枚举。
裁剪先测试相机frustumBoundBox，再测试六个平面，使用loose分区边界；不能用tight
几何边界排除无世界三角形但包含Atomic的叶节点。

每个可见扇区先提交自己的BSP draw范围，再访问环境成员；每帧去重后调用原native
DFF外观、距离及共享透明队列。队列仍在角色后、effects/UI前的原章节尾部排空。
天空/水保留已有独立尾部角色。BSP batch按draw预索引，避免每个扇区扫描全世界批次。
已验证的共享排序器、距离计算及8449分类未改。

本次绑定的是不可变静态环境。后续动态角色/物体须接真实同步与三组世界队列阶段，
不能假定创建一次的静态关联覆盖任意动画、移动或重新挂接。

## 验证范围

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

- `world-sector-final-original-comparison.json`：最终生产世界路径301项严格顺序通过。
- `world-sector-final-native/verification.json`：调用方重建、renderer及世界绑定
  先退场后flush仍完成301次绘制；重复绑定拒绝。
- `world-sector-production-numeric-comparison.json`：实际librw相机与SDK的3746球、关联
  枚举、84分区边界及41可见扇区顺序逐位一致。
- `world-sector-cameras3/comparison.json`：六个附加Q01世界的室内/室外中心相机，
  加Q01根分界的下邻float、相等、上邻float及两个方向，共12组全部一致。
  这是数值工作负载，附加场景没有冒充实际主线流程验证。
- CPU合同覆盖重叠、相切、空几何扇区、相机外包围盒、分界相等和损坏拓扑。

扩展测试曾真实失败：`world-sector-cameras`缺相机外包围盒裁剪，
`world-sector-cameras2`在精确分界漏了等号；失败记录保留，已分别修正并完整复测。
最终源码、平台构建与回归结果以`world-sector-production-audit.json`为准。

`world-sector-regression-final/validation.json`为23/23回归通过，章节三幅图在实际
产品Alpha Test状态下逐字节检查。旧历史Alpha状态关闭的默认检查会与产品状态
有49个颜色分量不同（`world-sector-chapter-stable.log`保留失败）；新增
`--chapter-original-alpha`明确选择真实产品状态且仍比较全部图片，没有放宽容差。

Linux实际菜单/新游戏烟测通过；Android新版无资产APK安装读回一致，实际新游戏
进入Q01/N01，同PID EGL1→2后暂停游戏状态/像素全同并成功单步，见
`android-world-sector-package.json`与`android-world-sector-context/verification.json`。
本轮Android运行验证为x86_64模拟器，不声称ARM64手机通过。18个Switch源纯语法
检查通过，无应用ELF/NRO构建，见`switch-world-sector-syntax/audit.json`。

`world-sector-production-chapter/`含三幅完整章节图、原版并排与绝对RGB相减图。
固定历史姿态的RGB MAE从0.3509784722降为0.3428111111；仍非整帧一致。另与当前
持帧图比较的结果明确标为诊断，因为原版比冻结动画夹具多推进过17ms。

尚需真实+268/+300/+284完整阶段及非环境owner、动态关联、剩余材质/阴影/动画、
非空战斗、完整第一章与各目标实机。UI不在本迁移范围，Apple验证按用户决定延期。

后续已确认本Q01的非环境队列owner为title01、item008和主角，并对照全部134项
加载期透明绑定；角色延迟提交仍待接线。见[角色／物件队列绑定](ACTOR_GEOMETRY_QUEUE_BINDINGS.md)。
