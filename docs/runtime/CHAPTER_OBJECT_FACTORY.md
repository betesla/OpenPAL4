# 章节物件工厂与原生帧准备

2026-11-08。接续 [SceneObjects事件](SCENE_OBJECT_RESOURCE_EVENTS.md) 和
[场景调度](CHAPTER_SCENE_PASS.md)。真实章节renderer内的工厂已通过固定原版观察点；
正式新游戏已默认注入；后续宿主资源交接与验收范围见
[ChapterHost图形交接](CHAPTER_GRAPHICS_HANDOFF.md)。Machine任务/奖励完整组合仍待完成。

## 创建与生命周期

ObjectResourceFactory在首次Action Select前创建实际ActorRenderer/world绑定，验证
名称、GOB类型和arena actor身份并拒绝重复所有者。工厂仅弱引用当前场景，Clear/load
后失效，不保留旧Impl/Engine/设备。绑定持有实际actor/world，旧游戏所有者可在安全
帧边界退场；这不代替EGL销毁前的显式解绑。

动画消费者在实际借用时才取得独占lease，静态对象不持有闲置动画producer。渲染器
不按GOB类型另写动作规则；Action复用ActorPlayback，其它类由各自真实所有者装配。
根和世界入离场仍沿真实事件执行。

## 帧数据流

1. 游戏更新动作、root和实际入离场。
2. PrepareObject复制外观/可见性，不写骨骼/root。SceneObjects.Model返回资源已生成
   的根矩阵，SampleFrames只读姿态缓存，供CPU距离消费者使用。
3. BeginFrame先验证所有存活入场句柄已准备，再同步关联，最后Camera begin。
4. DrawWorld传入真实句柄/外观。绑定对象禁止旧DrawActor的逐帧SetFrames/SetInstance；
   该帧提交后即使退场，也不能用旧入口重复提交。
5. ScenePass冲刷三队列；EndFrame清除准备标记。延迟命令保留冻结的真实资源。

DrawChapterSceneModels已接条件准备分支和手工绘制排除。正式 AdvanceArenaLoad 在
存在 ChapterSceneRenderer 时注入工厂；没有该 renderer 的兼容装配保留原路径。
原始 CSB 新游戏至 Q01/N01 首句对白的实际宿主交接有独立测试，见上述交接文档；
下文固定观察点合同仍是资源层证据，不能视为整章通过。

## 身份与诊断

世界关联新增中立入场handle。底层resource可表示复用槽位；章节WorldAssociations
按真实handle归一化为arena actor索引，不能假定两者相同。诊断只读已发布数据，不
触发LTM getter或排序。SetSubmissionObserver只传中立种类/索引/SceneSubmission，
延迟命令复制回调，捕获数据须活至flush。FrameQueue仅在当前提交阶段借出真实队列，
供独立主角/怪物所有者使用，无GL/librw/窗口对象。

## 原版合同与边界

`actor_world_queue_contract ... all-gobs PAUSES chapter-resource-events`复用既有CPK/
观察输入加载器，先退休独立资源，再创建真实ChapterSceneRenderer及其工厂和
SceneObjects。18个根由CPK/共享序列生成，7个Action经UpdateAction到观察时钟。
暂停Machine只用真实ActorPlayback初始化观察到的默认库姿态，不是Machine配置/任务
迁移。主角仍用既有独立共享播放器/资源，提交到章节实际geometry队列。

run1因新增预检异常类型未与API合同区分而失败；调用方合同现为logic_error，资源/
GPU运行错误分开，失败日志保留。run2严格通过14381条关联/顺序/sphere字、120/301
队列候选/距离字/入队及回调顺序和126个主角ID。局部RGBA与上轮逐字节一致，保存
绝对RGB差异图，不配准，不作为原版完整帧验收。

最终版另查错源/重复工厂、未准备帧不进入GPU、覆盖拒绝、flush前退场、再入场复用
槽的身份映射、旧工厂失效及原生资源归零。最终运行/整合状态见
`H:/PAL4/artifacts/librw-original-targets-20261107/chapter-object-factory-production-audit.json`。

旧章节基线的主角背部117像素差异仍未验收，未改图或降低比较标准。活动sequence.xml、
真实Machine/角色、EGL、完整原版帧/第一章和ARM64/真机继续推进，Apple验证暂缓。

最终扩展合同通过再入场/槽位复用与全部负例，原版数值对照和局部RGBA仍完全相同。
第一次扩展运行因测试夹具清空绑定数组后未恢复容量失败，已修正且保留日志，未改
断言。其余整合：旧路径256次入离场、DFF/失败清理、Linux菜单/新游戏通过；23项
历史GL3检查仍为22通过/1个旧章节图像失败，输出与上一轮场景调度结果相同，没有
新增像素差异。Android x86_64 APK编译通过但ADB/mDNS均为空，未安装运行；Switch
33源文件/34条生产者命令只做语法检查，未生成ELF/NRO。
