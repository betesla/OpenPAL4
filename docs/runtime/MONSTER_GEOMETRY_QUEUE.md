# 场景怪物的共用几何队列

2026-11-08。章节怪物的原生动画虽已接入，`MonsterSceneGraphics::Draw` 之前调用
`ActorRenderer::Render(appearance)` 时未转发帧队列，导致原8449选中的延迟Atomic
走即时提交。主角和NPC已有章节几何队列，不能为怪物另建或提前flush一个队列。

## 原版来源与接线

活动IDA的 `GameArenaScript_EnterCharacter`（0x51CAA0）在原对象活动时，依次调用
world、movement、animation、camera和Atomic注册；0x51CB20将真实Clump及world+300
传给 `RwPlugin_ProcessClumpAtomics`（0x65FA50）。现有PC适配
`native/renderware/arena_npc_scene_entry_native.cpp` 的怪物入场已复用这条共享回调。
本次复核的两个完整函数共287字节与原始PAL4.exe及仍持帧的实际原版进程全部一致。
这证明注册来源；不把静态字节核对当作移动版怪物整帧视觉验收。

正式 `DrawChapterSceneModels` 将 `ChapterSceneRenderer::FrameQueue(geometry)`
交给 `MonsterSceneRenderServices`，后者按已有共享怪物分派器的调用顺序，转交同一个
`ActorRenderOptions` 到 `MonsterSceneGraphics::Draw` 和实际 `ActorRenderer::Render`。
队列分类、距离键、排序、冻结命令及GPU资源租约继续由已有共享模块/librw后端负责。
本次没有复制分类/排序算法，也没有新增平台API到上层接口。

怪物阶段只提交；所有角色、NPC、怪物完成后，原 `DrawScenePass` 再执行既有队列阶段。
服务借用当前帧的队列；若提供提交观察回调，其捕获对象必须活到延迟绘制结束。
独立组件可以省略options；正式章节入口明确传入实际队列。旧GLES绘制不能消费这些
选项时明确拒绝，不静默退回即时绘制。

## 验证和范围

`pal4_monster_checkpoint GAMEDATA NEW_OUTPUT --native` 使用原M01/M02的20个实际
怪物实例及原共享渲染分派器。受控夹具把模型移到同一原点、显式选择动作并禁用距离
优化，便于观察资源，不是原版场景或AI/主线回放。

- 新测试在未转发options时失败：`actual monster dispatcher bypassed the shared geometry queue`。
  修复后M01每轮38项延迟提交，M02每轮118项延迟提交及4项默认即时绘制。
- 每场六轮真实分派/flush，M01累计228项、M02累计708项延迟提交；所有延迟项只在
  共用flush执行，未丢失。18组单实例及2组真实分派的设备恢复画面全同。
- 另两组在提交后先退休实际怪物GPU调用者和原生动画消费者，再flush已冻结命令；
  图像与未退休时全同。队列持有其实际旧资源，不依赖已销毁的MonsterSceneGraphics槽。
- 19项相关CPU合同通过；公共渲染头检查包含服务接口，禁止引入GL/EGL/SDL类型。
- Linux集成程序构建及静音离屏800x600主菜单/新游戏通过。Android x86_64 APK
  安装读回SHA一致，正常菜单至N01第4句，同PID EGL1→2、暂停状态/画面全同、
  单步及继续更新通过。N01实际怪物为0，不能据此表述为Android正数怪物/洞穴验收。
- Switch四条受影响的实际生产命令语法检查通过，没有生成应用ELF/NRO。
  Apple构建与设备验证按用户决定暂缓。

Android构建同时明确指定Gradle原生目标 `pal4_android`。AGP之前显式要求构建所有
独立合同，即使这些目标标为EXCLUDE_FROM_ALL。现在普通APK只构建真实应用依赖；
合同仍可按目标名显式构建。实际Ninja命令和成功APK日志已保存，未删除任何合同。

证据根目录：
`H:/PAL4/artifacts/librw-original-targets-20261107/monster-shared-queue-final-20261108`。
相邻 `monster-shared-queue-original-proof-20261108.json` 保存原版字节核对；
`monster-shared-queue-red-20261108` 保留失败运行产物，不覆写旧通过证据。
图像比较同时导出并排图与绝对RGB相减图，不配准、不放宽门槛。

NPC/怪物实际世界扇区成员关系、完整原版混合队列同帧对照、原版全帧画面、
非空玩法接线和第一章仍待验证。怪物根变换仍沿现有Draw路径，本次没有把它伪装为
已完成的入场/移动事件接线。原有117像素历史图形失败保留；没有UI迁移。
