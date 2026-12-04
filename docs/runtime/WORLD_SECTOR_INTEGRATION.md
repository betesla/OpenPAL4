# 世界扇区接线：独立公开接口证据

2026-11-07前置观察阶段。以下保留独立oracle的证据与当时10处生产顺序差异。
后续生产接线已使该301项队列严格通过，见[当前世界渲染实现](WORLD_SECTOR_RENDERING.md)。
前置观察本身未更改生产排序器、候选筛选或渲染行为，不能用录制顺序替代实现。
前置观察见[真实队列分叉](ENVIRONMENT_QUEUE_OBSERVATION.md)。

## 已取得的真实证据

证据根为 `H:/PAL4/artifacts/librw-original-targets-20261107/`。
原进程71872仍存活；request13是零帧额度，completed/granted保持2、clock5385787。
本轮没有推进原版帧、模拟输入、安装钩子或抢焦点。

`ports/tools/bsp_source_probe/sector_oracle.cpp`仅在独立Win32验证程序中调用
公开SDK接口。实际原始Q01-Q01.bsp来自既有C++ CPK导出；输入另包含持帧采集的
两个环境Clump共3746个Atomic的flags、局部球、世界矩阵，以及同一相机。
替代几何只提供包围球，不声称验证图像或私有几何管线。
程序在副屏创建隐藏800×600窗口，无声音、无Present；扇区和Atomic渲染回调只记录ID。

公开调用包括 `RpWorldStreamRead`、`RpWorldAddClump`、
`RpAtomicForAllWorldSectors`、`RpWorldSectorForAllAtomics`、
`RwCameraForAllSectorsInFrustum` 和 `RpWorldRender`。
没有复制匹配SDK的私有实现。该目标不在移动端或Linux游戏的链接图中。

实际取得84个扇区、41个可见扇区、14293条环境关联和322次不重复Atomic回调。
`read_world_sectors.py`随后只读遍历原进程的全部世界扇区；使用oracle编译输出的
公开SDK布局，并对所有读取重复核验。原版保留14388条全部owner关联；比较环境时
排除的95条其他owner关联仍完整保留在原观察文件，没有修改或丢弃真实对象。

全环境比较结果：

- 3746个实际世界包围球的四个float位模式全部相同。
- 84个扇区的loose/tight边界全部逐位相同。
- 每个扇区的环境成员及其原始链表顺序全部相同。
- 原版与SDK实际世界renderOrder均为2，即BACK2FRONT。

`compare_sector_queue.py`独立组合SDK访问顺序与当前生产native实际入队候选，
没有使用原版候选来筛选SDK结果。现有native的301个候选和距离键已经单独匹配；
322个SDK回调中被这些实际候选排除21个，所得301项输入次序与原版完全相同。
这支持“补齐世界扇区访问”这一方向，**不表示生产端已集成或原版排序门槛已通过**。
原10处差异对应的严格结果仍保留为失败。

主要文件：`world-sector-sdk-frustum.json`、`original-world-sectors-held13.json`、
`world-sector-sdk-original-association.json`、`world-sector-sdk-native-composition.json`；
最终重测和源码身份见`world-sector-integration-audit.json`。

## 后续实现边界

世界树、相机可见扇区枚举、Atomic关联及每帧去重放在图形所有者层，复用已有
`BspWorldSource`和librw的Frame/Atomic/Camera生命周期。上层只描述世界、环境层
和共享队列阶段，不接触GL、SDK指针、Win32结构或原进程地址。

渲染顺序是**运行中世界属性**。现有BSP流头的+32字段是colSectorSize，不能因为
它尚未读取就将其命名为renderOrder；BspWorldSource继续忠实表示原始流。
后端世界owner应明确持有前后顺序策略，并验证实际游戏是否在其他场景修改它。

当前环境资源是分别Render再共用尾部队列，单独反转clipNA或整层顺序无法表示
扇区间交错。需要真正的世界级环境组合入口；不能把原版301项ID序列或SDK导出物
加载进生产端作为排序缓存。全局同距规则和已验证的共享排序器不应修改。
Frame脏同步决定关联插入时序，不能只凭Clump列表推断一般动画或重新挂接的顺序。

本帧的数值检查还表明，扇区裁剪使用loose分区边界，不能换成tight几何边界：
常规六平面测试在loose边界得到41项，tight只得到21项，遗漏空几何但含Atomic的
扇区。通用BSP分界和由远到近遍历在本帧符合公开接口输出，但尚未实现为产品模块，
也未用多场景、相机恰落分界、球体相切、动态重挂接证明完整语义。

接线验收仍须覆盖真实+268/+300/+284阶段、非环境owner、资源回滚/重复绑定、
同距和别名、多场景相机，以及原版/移植版并排与绝对RGB差异图。
UI不迁移；Apple构建与实机验证按用户决定延期；未构建Switch应用ELF/NRO。
