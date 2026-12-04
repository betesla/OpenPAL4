# 章节场景尾部的共享调度与独立队列

2026-11-08。章节渲染器已从手写 sky/water/单队列顺序改为调用既有
`GameWorldScenePass::Process`（原版 0x51A1C0）。本模块不迁移 UI，也不宣称完整
原版 GPU 帧或第一章已通过。

## 数据流

上层只依赖 `ChapterScenePass`、`SceneFrameQueues` 和 `ArenaSequenceRenderList`，
不传递 librw、OpenGL、窗口或平台指针。适配器严格映射调用局部的资源角色，复用
原游戏调度器；不复制其算法。调度顺序为：

| 阶段 | 实际消费者 |
| --- | --- |
| world+132 | 天空资源 |
| world+448 | `ArenaSequenceResources::Render` 的真实序列集合视图 |
| world+112 | 水面资源 |
| world+268 | 独立第一队列 |
| world+300 | 角色/物件 geometry 队列 |
| world+284 | 环境队列 |

此前环境和角色不能共用一个距离排序队列：原版在各自队列内排序，跨队列保持阶段
顺序。ChapterSceneRenderer 的环境延迟提交现在进入 284，Actor/Player 原始 8449
延迟提交进入 300；268 保留自己的实际提交入口，不制造占位绘制。资源/姿态由既有
后端冻结并持有至 flush/帧退休，异常仍由章节帧所有者清理，不能重放半帧命令。
世界关联同步现在在 device.beginFrame/Camera begin 前执行。

## 序列资源与缺失文件

原共享 `GameArenaSceneResourceLoader::Load` 从 arena+4 的世界根路径拼接
`sequence.xml`，并非每个场景 CPK 内的一份文件。`ArenaSource::ReadOriginalWorldSequence`
读取用户原始 `gamedata/PALWorld/sequence.xml`，保留混合大小写路径解析和原始字节，
不创建缓存。文件不存在时才能创建禁用的序列视图；零字节文件是“存在”，不能伪装成
缺失。当前持帧原进程的序列 enabled=0、资源向量为空，与原始目录的文件缺失一致。
只读稳定快照保存在 `original-arena-sequence-stable-snapshot.json`，它不是新持帧验收。

`ArenaSequenceRenderList` 是渲染阶段的集合视图，资源创建/更新仍由实际所有者负责。
启用集合时按原数组顺序调用全部实际资源，透传相机；禁用集合走原共享函数的 flag
分支。它不实现 sequence.xml 解析、纹理帧装载或动画更新。当前章节若发现实际文件，
会在替换旧章节资源前明确拒绝缺失的装载绑定，不能把它吞成空列表。
完整的活动序列资源装载仍是后续工作。

## 验证与边界

CPU 合同覆盖 world-loaded gate、sky/sequence/water/三队列顺序、相等距离的原排序、
相机传递、禁用/空集合、缺失回调拒绝、帧资源租约以及序列异常后的停止与清理。
真实章节 GPU 合同还检查原始文件缺失、空文件存在、原字节读取和拒绝后旧章节保留。

`actor_world_queue_contract` 使用同一生产调度入口冲刷实际 CPK 资源的两条队列，
并将结果与保存的原版 268/300/284 队列观察严格比较。其当前局部夹具没有天空/水面，
也不是章节主循环接入后的完整图像验收。整合结果、差异图和源码快照以
`H:/PAL4/artifacts/librw-original-targets-20261107/chapter-scene-pass-production-audit.json`
为准；历史图像断言若不同，必须保留失败并定位，不能替换基线制造通过。

本轮整合结果：真实世界关联14381条、120/301队列的候选/距离字/回调顺序及126个
主角绘制ID仍严格匹配原版保存记录；局部世界GPU图与上一轮逐字节一致。
256次进出场、DFF/晚期失败清理和Linux菜单/新游戏通过。23项旧GL3回归中22项通过，
`chapter-resources`的旧图像断言失败：environment保持相同，scene-actor/combined
各117像素变化，范围(388,295)..(415,332)，集中在主角背部。已保留严格失败和绝对
RGB差异图，未替换基线；旧夹具主角C01时间0.731，当前原版持帧时间0.034，不能用
后者截图直接判这117像素与原版一致。

另一次明确关闭历史图像断言的完整捕获通过，执行了全部三张输出、原始序列文件的
缺失/空文件/字节读取与拒绝替换检查，以及GPU资源清理。它不是旧图像回归通过。
Android x86_64 APK编译通过，未安装运行；Switch33源文件/34条生产者命令仅语法
检查通过，无ELF/NRO输出。Apple设备验证按用户选择暂缓。

后续[章节物件工厂](CHAPTER_OBJECT_FACTORY.md)已实现 renderer 内的实际工厂、准备及
世界遍历入口，正式新游戏默认注入仍待完成。剩余接线包括 Machine 与角色
所有者、活动序列资源、EGL 资源退休/重建，以及完整原版帧和第一章流程验收。

后续已定位上述117像素差异的提交方式边界：保持其它输入，仅将主角切回旧即时
Render，三张图便逐字节复现历史基线；单纯合并队列不能复现。测试现完整记录三图
并执行资源检查后才返回图像失败，普通生产门槛仍非零。详见
[章节图像门槛诊断](CHAPTER_IMAGE_GATE.md)。这不证明原EXE在该时钟的整帧等价。
