# 原生环境 Clump 的距离状态

2026-11-07。上层继续使用共享 `RwPlugin8450`，不在 librw 后端另写距离、
淡出或碰撞标志算法。UI 不在本次迁移范围。

## 数据与生命周期

`NativeSceneResource` 通过 librw 的公开 Clump/Frame/Geometry/Material 接口生成
只含数值的 `ClumpDistanceSource`。Atomic 顺序恢复原版头插遍历顺序，几何与材质
ID 保留对象别名关系，不按地址排序、不按内容合并，也不再解析第二份 DFF。

`ChapterHost::environment_distance` 属于当前 arena，借用同一
`DistanceOptimization`。`ChapterSceneRenderer` 只对原版启用8450的 clip/trans
取得绑定；clipNA、水、天空不挂此回调。新 arena 创建新 owner，资源构建成功后
随 arena 提交；安卓 EGL 重建继续使用旧 owner，并逐位检查新资源的有效描述。
关闭游戏先释放环境状态，再释放距离引擎。延迟 GPU 命令只保留已计算的材质值，
不保留本帧借用的回调。

视锥筛选先于 `EvaluateAtomic`；`BeginWorldFrame` 清空本帧可见输出，不清除
未访问 Atomic 的插件/材质历史。静态球心变换使用已验证的 RenderWare SSE
运算分组；历史角色路径不在本次悄然改动。每 Atomic 的 draw 索引在绑定时建立，
避免每次回调扫描全部 draw。

`ChapterSceneRenderer::SceneResource::Prepare` 把 `EvaluateAtomic` 的只读 draw span
直接交给 native renderer。native material 构造只读取每个选中 draw 的可见性和颜色；
UV 变换继续来自同一帧的 `appearance`，不在每个 Atomic 回调里复制/合并整张表。
该简化只在同时存在距离回调和非空UV外观表时去掉复制；不能用draw总数推算实际收益。
原始Q01的clip/trans外观表均为空，旧代码已走不复制的路径。水/天空虽有UV，
却不挂距离回调。此改动未消除Q01实际逐帧233MB复制；该先前推断已撤回。

## 原版对照

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

- `environment-distance-exe-audit.json`：663470/663590/663430/663240/6632A0
  五个已共享游戏函数的 IDA 字节与指定原始 PAL4.exe 全同；没有新增库算法重写。
- `original/environment-distance-held7.json`：原进程持帧只读观察；引擎阈值1200，
  clip3646个 Atomic。相机来自显式持帧观察，因为 EndUpdate 后 engine camera 为空。
- `environment-distance-original-final-comparison.json`：3646个局部球、矩阵12个
  有效浮点分量逐位一致；305个视锥候选的碰撞标志一致；284个实际渲染回调候选
  的全部材质 RGBA 一致。矩阵非数值标志/填充字不当作浮点矩阵比较。
- 四个不参与本帧绘制的 Atomic 保留了原进程较早帧的材质颜色；冷启动诊断没有
  重放这段历史，明确保留为未验收项，不注入原版颜色或放宽比较。
- `environment-distance-final-native/`：真实 Q01 clip 绘制、GPU资源销毁/重建后
  同一CPU状态及像素完全一致；含配对图与绝对 RGB 相减图。
- `environment-distance-production/`：同一冻结原版 Q01 整帧，无配准，RGB MAE
  从前一检查点0.4278784722降到0.3509784722（0–255）；仍不全同。

CPU 合同覆盖离屏状态保留、重建复用、描述变化拒绝且不损坏旧状态、新 arena
不继承颜色，以及既有角色共享材质/开关/重置行为。

后续集成检查：`environment-distance-regression/validation.json` 的23项全部通过，
实际 ChapterSceneRenderer 三张图与已启用距离回调的探针输出逐字节一致。
`android-environment-distance-package.json` 确认安装读回哈希一致，APK不含游戏资产
或Windows二进制；实际主菜单新游戏经开场进入Q01/N01。随后
`android-environment-distance-context/verification.json` 确认同PID EGL1→2、暂停玩法
状态不变、恢复像素完全一致，重建后的实际renderer单步一帧成功，含配对/相减图。
这次安卓运行验证了实际生命周期，没有冒充同PC固定视角的图像对照。
`switch-environment-distance-syntax/audit.json` 的14个源文件通过纯语法检查，
检查前后未生成应用ELF/NRO；不代表Switch应用链接或真机GPU验证。

本轮汇总及源码哈希：`environment-distance-integration-audit.json`。前一检查点
`native-environment-integration-audit.json` 保留为历史记录，不覆盖其源码哈希。

## 验收边界

本项不是完整第一章、全部队列候选顺序或动画/阴影验收。尚需相同历史输入的
完整状态重放、角色与环境完整阶段、地面阴影及非空战斗。隐藏/无用材质槽与原
顶点分类已在后续限定合同接通，见 [GEOMETRY_ALPHA.md](GEOMETRY_ALPHA.md)；
这不等于每帧完整候选顺序验收。
桌面测得的耗时不能直接证明 Switch 60帧。Apple 构建/设备按用户安排延期；
该轮未构建Switch应用ELF/NRO；后续用户已明确要求真机测试，2026-11-11已构建0.3.5，
设备验收按下文及Switch当前记录读取。

## 2026-11-11：Chapter 环境外观视图

`SceneResource::Prepare` 的 Atomic 回调现在直接返回
`AtomicDistanceInstance::EvaluateAtomic` 的只读 span。frame-local UV 仍由已准备的
appearance 提供；native material 构造只覆盖 per-draw visibility/color。回调仍在同一
Atomic 选择后同步调用，提交和材质消费位置不变。

静态基准 `pal4_chapter_atomic_appearance_bench` 使用3,648个Q01 clip draw和500个
Atomic回调，比较旧整表复制/UV合并与直接span读取。旧路径每帧复制1,824,000个
`DrawAppearance`（145,920,000字节），再写87,552,000字节UV，总计233,472,000字节；
两次20轮夹具测量分别为104.015–125.294 ms与0.016–0.035 ms，输出checksum相同。
该耗时与字节数仅属于人为强制非空UV表的合成夹具，不是Q01实际工作量。
2026-11-11重新读取原始CPK并通过实际WorldUvAnimations得到：world/trans/clip/clipNA
均为0项，water为20项、sky为3项；后两者不挂距离回调，因此Q01旧路径未执行上述复制。
证据：`H:/PAL4/artifacts/switch-librw-test-20261110/q01-uv-workload/world-uv-workload.jsonl`。
测量在后续已知`truncated package header`故障之前写出；不把整项合同记为通过。
实际Switch瓶颈仍待scene.pass子阶段计时定位；不由此基准声称整帧提速。

使用同一WSL offscreen、VAO关闭、uniform cache关闭及原held3姿态做旧/新 raw 对照：
Chapter的environment、scene-actor、combined三张800x600 RGBA全逐字节相同；环境
resource rebuild前后图同样相同。material alias四张图、nested HW_TH03.1四张图、
Atomics状态报告、资源读取日志及提交序列报告均与旧路径逐字节相同。证据在
`H:/PAL4/objs/chapter-appearance-old-20261111-*`和
`H:/PAL4/objs/chapter-appearance-new-20261111-*`。

范围限制：WSL offscreen运行报告无法访问`/dev/dri`，不是实体GPU验证。Chapter
合同确实保存了三张新 raw 图，但随后在序列资源检查处报`truncated package header`；
而它引用的历史图像基线与当前offscreen输出也仍有大面积差异，故这不是历史图像
门槛通过。可信的此次比较仅是同构建、同运行环境的旧/新raw全同及对应状态/提交记录
全同；完整Chapter契约后续 package 检查仍待单独修复。
