# NPC主角色/阴影批量检查点

后续所有批量恢复入口共用准备句柄；章节在全局Frame验证成功后才提交CPU，见
[NPC_FRAME_TRANSACTION.md](NPC_FRAME_TRANSACTION.md)。立即恢复入口仍只负责组件域。

2026-11-10新增显式 `CanSuspendGraphicsWithShadows`、`SuspendGraphicsWithShadows`、
`ResumeWorldGraphicsWithShadows`。普通actor-only入口仍保留阴影拒绝。新路径复用同一
批量状态机，不重建CPU NPC、碰撞和ActorPlayback，不重放显隐/根/动画事件。

先验证所有生产者可分离、实际资源借用数及完整主角色/阴影状态，再冻结游戏，
分离动画并显式退休真实owner。保存的主角色及可选binding状态不在部分失败重试时
覆盖。退休和恢复的检查点范围必须相同，禁止误用普通恢复接口丢掉阴影。

完整工厂收到实际NPC的92字canonical prefix及已保存的组合状态，必须先准备主角色、
shadow和已导入world entry，再采用这个实际分配。批量层检查准备状态、完整组件、
canonical地址身份、UV策略、原model、world entry唯一性、生产者可重绑状态。
全部候选准备完再复核并提交；失败释放所有候选、归还新阴影身份，保持CPU冻结。
工厂不得替换/修改CPU prefix的其他内容；接口不是原生地址或图形API透传。

诊断使用原始CPK、真实NPC、两种提交模式，包含第二个候选失败、重入拒绝、不同
canonical分配拒绝、保留实际ActorPlayback和移动/更新续行。world集合及全局Frame
顺序仍须外层保存/恢复，此接口本身不表示ChapterHost恢复完成。

本轮多NPC测试同时暴露新建辅助相机的未生成深度映射缓存读取。librw的create、
clone、streamRead未初始化zScale/zShift；只有原calczShiftScale生产它们。新增
depthMappingValid仅跟踪这条真实生产路径，检查点未生成带为空，恢复不运行setter、
不补零，不改变原有公式/调用顺序。独立诊断故意毒化未生成带，验证不读取，并验证
真实near-plane setter发布、clone未复制缓存、冷/暖恢复及坏值拒绝。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/npc-shadow-batch-20261110/`。
最终执行结果以该目录审计为准，不能将编译或失败场景当作通过。Q06/QN05已暴露
GL3蒙皮palette校验失败；M01/1在修复未生成缓存读取前出现不稳定/非有限快照。
这些历史失败保留，不替换原版基线，不降低比较门槛。

后续默认ChapterSceneRenderer工厂及显式全局Frame接线见
[CHAPTER_NPC_SHADOW_RECOVERY.md](CHAPTER_NPC_SHADOW_RECOVERY.md)。SceneObjects组合
批量路径和ChapterHost跨域事务仍开放；UI不在本任务范围，Apple设备验证延期。

## 最终执行结果

SDL、EGL、Android均在原M01/1的5名NPC（3份原shadow资源）上完成两种模式：
模式1遵循原默认load policy，模式0是已显式标注的受控world-membership覆盖。
每模式另隐藏一名带shadow的NPC，保留其Clump/light并验证没有camera的状态恢复。
第二候选失败、重入和不同canonical分配均被拒绝且可重试；实际CPU播放器身份不变。
恢复后正常移动并Advance四帧，与未退休的独立librw控制集合逐完整组件状态和RGBA
相同。控制集合使用原资产及共享游戏代码，不是原EXE同帧对照。

捕获分别在每组自己的post-draw边界进行：下一台相机会同步全局脏队列，不能把
一组已被下一相机消费后的render root与另一组刚绘制的根直接比较。修正只移动
观察时点，没有跳过root/dirty字段、强制同步或覆盖结果。此前错时点报告保留。

三个最终输出均为 `*-final`，每端深度缓存冷/暖/毒化检查通过。普通无shadow NPC
原入口回归包含两次完整Engine重建、hidden恢复及真实J01等待任务一次完成；
ChapterHost原CSB、阴影binding、全局Frame与CPU公共头回归通过。
ARM64与Switch各八份生产源（包含librw相机真实生产者）语法检查通过，未构建游戏包。

Q06/QN05已用最终二进制重测，仍在131-bone/6-used的GL3 palette校验处abort，
保留为独立未完成门槛；不能用M01通过覆盖它。跨后端图像和原EXE整帧门槛仍开放。

图像最终审计：三端初始独立控制6对、批量恢复6对、续行24对，以及binding/全局
Frame/普通NPC回归32对，共68对同端图像逐RGBA字节一致；全部附原尺寸并排及绝对
RGB差异图。额外SDL/EGL与SDL/Android各两对整图均有差异，0/4通过，原始差异保留。
历史错时点夹具即使图像相同也不视作完整状态通过。详见证据根final-audit.json。


Q06 palette follow-up (2026-11-10): the original-shadow abort is resolved;
see [Q06_SKIN_WEIGHT_COUNT.md](Q06_SKIN_WEIGHT_COUNT.md). Historical and
cross-provider visual differences remain failed gates, separately from recovery.
