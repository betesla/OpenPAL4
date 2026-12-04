# Atomic距离裁剪与渐隐

公共模块`atomic_distance`不依赖平台或GPU。Android/Switch共用原处理器；GLES只接收绘制批次的可见性和RGBA，并报告实际提交三角形数。

## 原行为与所有者

- `0x5D5620 → 0x663750`：脚本120通过`ScriptCameraDistanceOptimization`写8450引擎开关。
- `0x663380`：处理整个clump，保存原回调并将几何的所有材质设白；重复安装不重置状态。
- `0x663470/0x663590`：以Atomic首Morph球心、当前骨架/实例矩阵与真实相机位置求距离，复用原`GameVectorMath`近似长度。达到阈值则不提交；阈值内50单位将RGBA四通道一起渐变；重新进入内侧恢复白色。
- 关闭开关会继续调用绘制回调，并保留此前材质颜色。不会擅自恢复白色。
- `0x5CD050/0x5CD150`：原默认档位明确为1，对应1200单位；档位0对应1800。原设置模块的`DefaultState/ScaleDistance`与原Reset/Apply共用这些值；这里只接Atomic距离，不冒充尚未接入的效果系统范围设置。

`DistanceOptimization`持有每个运行时的引擎开关和阈值。`AtomicDistanceInstance`借用不可变Actor，持有每个实例的Atomic插件位和可变材质，保持共享几何/材质槽引用；按原逆流遍历顺序调用`RwPlugin8450`，在原回调点保存该Atomic的实际绘制外观。适配用经过检查的整数句柄，不截断宿主指针，也不模拟SDK私有对象实现。

角色、NPC和GOB分别保留实例；切场释放旧场景实例，玩家实例继续保留。EGL只重建GPU，CPU材质及插件状态继续存在。场景装载恢复原启用开关，脚本120再修改同一状态。BSP世界扇区不经过这个Atomic插件。

## 输入与边界

必须有P4AR v3的Atomic/几何/共享材质/批次映射，详见[角色格式](ACTOR_FORMAT.md)。旧v1/v2明确失败，不能以整个模型的合并球或绘制批次数量猜测。顶点与Atomic矩阵取自同一次动画采样，包含HOLD、混合和实例缩放。

当前支持已装载的骨架动画和首Morph球心；没有绑定Morph目标切换、原SDK所有数值等价、跨原生clump克隆的材质所有权及其他材质插件。这里的通过不代表整个RenderWare或章节完成。

## 验证

主机覆盖逐Atomic远近、实例/相机/骨架变换、50单位渐隐、关闭保留颜色、重新启用、共享几何和共享材质；原GlobalDataSettings独立回归。GLES检查裁剪后无提交、灰度RGBA的实际混合像素以及白色恢复，保留透明深度写入规则。

`atomic-distance-probe.json`保存引擎状态、各实例更新帧数、原回调次数、裁剪数、批次可见性和RGBA；`status.json`记录`gpu_atomic_appearance_contract`及实际对象/NPC提交数量。连续验收核对原CSB调用顺序、120之后66就绪，并比较EGL恢复前后的材质和可见性。设备最终结果以[安卓状态](../history/android/STATUS.md)为准。

## 地址表实验

`PAL4_DISTANCE_HASH_MEMORY=1`可将适配器的地址表由`std::map`切换为
`std::unordered_map`，默认仍为0。地址只用于插入和精确查找，不依赖迭代顺序；
缺失地址仍通过同一检查抛出异常。此开关不改变8450处理器或调用顺序。
在Windows Cygwin GCC 12 Release、双Atomic受控输入下，运行
`pal4_portable_atomic_distance_tests --bench`五次，10万帧中位数从19.471 ms
降至13.318 ms；最终报告相同，普通距离合同通过。这是主机微基准，尚未比较
Switch设备帧时间，不代表章节帧率收益。

`PAL4_DISTANCE_TRACE=1`是默认关闭的专项诊断，报告每帧地址读写、Atomic
分派和实际绘制回调。`tests/original_q01_atomic_distance_ab.cpp`复用原始Q01
资源装载合同，在37个Actor的绑定姿势上以三个受控相机位置依次评估517个Atomic。
Linux主机两种地址表共1551次调用的逐次报告逐字节一致（73,006,801字节，
SHA-256 `1fa067906fb789557c8e2143ea437c7bba1a73f2ee517773d45a09ada59fc2a7`）。
去除逐次报告中的重复前缀后，事件包含26385次读取、2075次写入、1551次分派
和1034次绘制回调，另有517次裁剪。此受控遍历不等同设备的视锥筛选或真实
帧时序，也不包括环境Clump，仍需Switch A/B性能和画面验证。
