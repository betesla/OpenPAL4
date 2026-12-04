# 角色逐 Atomic 外观消费边界

2026-11-09。正式 ChapterHost 的主角、NPC、场景物件及 MonsterSceneGraphics
已由提前批量Evaluate改为逐Atomic调用现有共享8450实现。此处记录8452接线的
前置改动；后续实际NPC/GOB绑定与检查点已接入，见[NATIVE_ATOMIC_FRUSTUM](NATIVE_ATOMIC_FRUSTUM.md)。
真实移动消费者、原版整帧和第一章仍未验收。

## 分层与生命周期

`actor_atomic_appearance.h`只暴露ActorAtomicContext中的Atomic索引、数值矩阵/
相机读取函数，以及返回DrawAppearance的同步回调，没有rw/GL/EGL/SDL平台对象。
ActorRenderOptions持有可选回调，与提前计算的外观span互斥；librw只在实际遍历/
候选选择到该Atomic后调用，在其8449入队之前完成。当前原生render标志决定选择，
不能被最初加载时的标志覆盖。没有可绘制mesh的已选Atomic也执行游戏回调，
以保持共享材质/几何状态对后续Atomic的影响。

AtomicDistanceInstance的BeginAtomicFrame仅开始一个渲染采样周期，不同步Frame。
EvaluateAtomic(context)通过原有RwPlugin8450调用顺序按需读取LTM和相机；关闭优化时
不调用这些getter。原生动画/根事件生产者的getter读取实际源Frame LTM，
不读取render-only Skin重接Frame。显式数值姿态夹具保留已有后端矩阵适配，
避免错误读取未被数值姿态更新的原始bind Frame。相机来自实际当前渲染相机。
原世界/环境的BeginWorldFrame及受控旧Evaluate入口保留，不能将两种周期混用。

getter和回调只在当前调用内借用；不允许保存到延迟任务中。异常会清除活动借用，
重入Begin/Evaluate被拒绝，不伪造整帧事务回滚。延迟绘制保留真实资源、姿态及当前
Atomic自己的mesh材质副本；其它Atomic随后修改共享外观或调用者退休不改变已入队
内容。快照按实际mesh数量存储，不为每个Atomic复制整份Clump外观；统计也用
预先建立的Atomic→draw索引，避免每个Atomic扫描整份draw表。

实际世界遍历可能不访问某些Atomic，8450历史材料/分类应保留。Begin只清本轮绘制
可见性及计数；不为未访问Atomic计算矩阵、重置插件或伪造采样。世界角色统计改为
world pass后读取真实已提交数量，不在统计路径额外执行外观回调。

所有CPU距离owner继续属于ChapterHost/MonsterSceneGraphics。上下文重建保留其
历史；ActorRenderOptions不是存档格式，EndFrame释放临时回调，下一帧重新绑定。

## 验证与边界

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/atomic-appearance-20261109/`。

- CPU合同覆盖与既有逐Atomic入口报告全同、按LTM→相机顺序读取、关闭优化零读取、
  重入拒绝、异常后借用释放及运行时选择覆盖加载时标志。
- 原指令点变换语料131组/393分量经新同步回调与既有入口报告一致，原版预期位值
  另由报告检查；关闭优化保留最后实际采样。
- 实际原包主角131回调、117入队、126绘制，1,572个源LTM数值词与原生检查点相同。
  共享span被后续Atomic及调用者改写后，材质快照整帧零差；调用者、回调和renderer
  在flush前退休的画面也零差。测试不把同后端自一致视作原版画面等价。
- 正式原CSB新游戏ChapterHost图形交接/候选失败重试，以及20个原包怪物的原生
  生产者/实际共享分派/上下文退休恢复通过。每组图像对照保留并排及绝对RGB差异图。

最终Android构建、平台检查和图像数值以证据根production-audit.json为准。
最新APK实际安装读回全同，正常新游戏至第4句通过；同PID真实EGL1→2恢复前后
RGBA全同，单步通过。Android独立合同使用APK同一原生构建配置及生产静态库，
131组/393个原版预期分量全同，工具/数据读回核验，未重启游戏。

旧版集成夹具与本轮有2,327个差异像素，观察集中在烟雾区域；旧运行没有记录自然
时间输入，不能据此归因于本次代码。补记实际CRT状态后，同一新二进制的两个
正常新游戏运行分别取到1794158088与1794158099的时间种子，抽样次数亦不同，
两图仍有烟雾差异；每轮自身恢复前后的RNG与图像均保持。自然时钟输入没有对齐的
跨运行图不作为严格回归通过或失败。原先2,327像素差异尚未完成因果归因，
不放宽比较、不清理失败证据。原版与实际Android第4句的并排及绝对RGB差异图
也已保存，因相机、动画和粒子时间未对齐，仅作诊断。

后续8452实际NPC/GOB绑定、Reset与图形检查点已接通，逐Atomic先分类再继续
8450/8449；见[原生8452接线](NATIVE_ATOMIC_FRUSTUM.md)。真实移动消费者及怪物
入场绑定、历史117像素门槛、同输入同钟原版对照继续开放。
不迁移UI，不生成NRO；Apple平台按用户决定延期。
