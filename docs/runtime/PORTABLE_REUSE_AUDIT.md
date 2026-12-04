# PC与移动端共享逻辑核查

2026-11-09 Machine逐帧组合：MachineFrame直接调用共享GobMachine::UpdateRuntimeAndTasks，
两个实际typed任务容器复用已抽取的调度器。LocalFloat可在同一owner图像上先运行
Machine任务、再采样平台位移，不复制分支/时钟算法。受控服务与真实任务工厂之间
的验收边界见[Machine逐帧组合](MACHINE_FRAME.md)。

2026-11-09任务调度复用：将PC NativeScriptObjectRuntime中既有容器/生命周期调度
抽成共享ScriptObjectTaskRuntime，原生层只保留指针view与memcpy。便携端借用实际
typed ObjectMemory图像，不另建Machine调度算法；128场景/16,384更新的跨存储输出
逐字节一致。此结果不代表真实Machine工厂或LocalFloat任务owner已接通。
边界见[共享任务运行时](SHARED_SCRIPT_TASK_RUNTIME.md)。

2026-11-09后续：LocalFloatFrame直接调用共享GobLocalFloat::UpdateMachineAndActor，
ObjectMemory借用真实owner图像，任务/角色资源提交必须由真实服务提供。根事件区分
Matrix修改与Frame通知，不复制跟随算法。受控SDK组件与生产接线边界见
[LocalFloat逐帧适配](LOCAL_FLOAT_FRAME.md)；type2完整任务owner仍未启用。

2026-11-09：LocalFloat的轴/角度需求沿用共享GobLocalFloat消费者，实际Clump根查询
接入已获准的隔离数学层；复用PC24、表Length/Normalize，不另写游戏yaw逻辑。
匹配SDK、Linux、Android的数值及真实资源验收见
[根旋转查询](ROOT_ROTATION_QUERY.md)。完整LocalFloat owner尚未启用。

2026-11-05，针对“是否重复写PC已有移植逻辑”的关键链核查；不是整个仓库的穷尽审计。

## 已共享的游戏行为

| 功能 | 便携消费者 | 共享实现 |
| --- | --- | --- |
| 控制器帧／状态 | controller_original.cpp | PalActorControlFrame／Dispatch／StatusMode等 |
| 对白与配音 | dialog.cpp | ScriptTalkHandler／ScenarioDialog等 |
| 战斗Player属性重建 | combat_player_model.cpp | ActorManagerPlayerStatRefresh、GameDataRaceStats |
| 角色球体合并 | actor_bounds.cpp | AtomicPositionUpdater；平台提供实际变换／Length |

便携Runtime实现负责真实资源、对象所有权和平台服务，不以“存在适配文件”判定游戏行为重复。
共享调用是否完整仍须同输入验收；共享一个入口不能证明整个子系统已复用。

## 已发现的重复及处理

1. world.cpp的FindFloorFromAbove另行实现世界射线、范围判断与最高点选择；与原版有限线段、
   atomic局部空间、碰撞树路径不同。现有数值差异已证明这条替代算法不可作为原版等价实现。
2. PC的clump_collision_query_native.cpp也重复了最近triangle／atomic选择和结果插值。
   仓库已有game_world_collision.cpp，实现661A50／661B30／661B70；不需要再新增一份共享内核。

当前收敛方向：两端均调用现有ConfigCompositeCollision／GameWorldCollision游戏层，
原生SDK后端和便携后端分别提供实际遍历。native adapter改用共享实现后的合同和编译结果
单独留档；便携生产查询接通前不宣称重复已全部消除。

## 平台后端的必要差异

PC使用Win32 x86 RenderWare SDK；Android／Switch无法链接这些COFF库。
用户已分别批准隔离的必要数学与碰撞查询兼容模块。它们是第三方后端，
不是重新维护游戏规则；所有权清单仍保留原库归属。
公开SDK三角形宏直接编译未修改的头文件，必要树遍历按原EXE／匹配SDK验证。
Android媒体／音频和Switch系统接口仍各有平台适配，游戏配音触发规则复用ScriptTalkHandler。

## 后续代码审查原则

接新功能前先检索src/src、src及原生实际调用链；已有游戏函数则接Runtime，
不要以便携目录新增另一个选择／状态／插值算法。若现有实现耦合平台，先分离实际平台调用，
保留一份游戏规则与共享测试。旧替代路径待实际消费者迁移并验证后清理。
不得将诊断夹具、source-less合成几何或仅编译成功当作原版主线通过。


## 2026-11-09 世界UV重复逻辑收敛

新WorldUv所有者中的材质去重与六层更新循环已替换为现有共享
RwDictSchema::AddUVAnimToList及GameWorldRenderer::UpdateRenderParameters。
原资源访问顺序与真实库对象由适配器提供，不改写另一份列表规则。共享字典源文件
从arena移到独立目标，UV组件不反向依赖arena。
证据及明确验证边界见[WORLD_UV_DISPATCH.md](WORLD_UV_DISPATCH.md)。

## 2026-11-09 实时Clump碰撞边界

新增资源查询适配器复用现有GameWorldCollision选择、并列命中处理和交点插值；
真实Frame矩阵、原始局部几何与碰撞树由librw资源提供。没有另写一套最近命中算法。
Linux/Android最初各2,400条记录与匹配SDK逐字节一致；当时通用逆矩阵明确拒绝。
后续明确绑定target0消费者后，扩展至六份真实资源共7,200查询逐字节一致；
多目标分支按原库线性访问原三角形，未添加动态morph插值算法。
LocalFloat实际注册/消费者/生命周期尚未接通，不能以组件通过代替主线通过。
完整证据和保留的矩阵标志反例见[ORIGINAL_CLUMP_COLLISION.md](ORIGINAL_CLUMP_COLLISION.md)。

后续次级移动适配器同样复用PalMovementSecondaryChild集合、最高点、阈值和
Enter/Leave规则，只提供逻辑身份存储与真实资源查询端点。SceneMovement已有
可借用该集合的消费接口，Linux/Android真实DFF组件检查通过。实际LocalFloat
GOB生产者仍未接入，type2继续拒绝；不能把测试回调计数当作人物跟随通过。
见[MOVEMENT_SECONDARY_HELPERS.md](MOVEMENT_SECONDARY_HELPERS.md)。
target0分支的原库字节证据、资源模式和边界见
[BASE_TARGET_CLUMP_COLLISION.md](BASE_TARGET_CLUMP_COLLISION.md)。

2026-11-09后续：由SDK公开API构造的四种树/目标反例共4,800查询通过SDK、Linux、
Android逐字节对照，证明多目标target0确实忽略静态树；零命中控制明确要求退出1。
另以公开MatrixInvert边界比较5,632组输入，3,355组直接librw结果存在位差，
当时未删除通用逆矩阵拒绝检查，也未新增私有逆矩阵算法；完整失败证据见
[MATRIX_INVERSE_FIDELITY.md](MATRIX_INVERSE_FIDELITY.md)。

后续通用逆矩阵已在librw公开方法内作限定PC24数值适配，保留库的余子式算法，
未在游戏层引入第二套inverse。共享旧RoundPc24提取为一个内部头，避免重复。
38,400矩阵与SDK、34,368标量操作与真实x87均在Linux/Android逐字节一致，
六份实际资源7,200条缩放/反射/剪切查询通过。只接通有限输入且有限结果；
原库+0/-0行列式整数位判断已回到指令修正文档，非有限结果仍拒绝。


2026-11-09 Machine资源盘点与奖励接线：原数据库引用的292条场景路径中，
258份GOB可读取；34缺失路径和263缺失任务段明确保留。第一章无LocalFloat，
优先三个宝箱的action3与七条type7/8奖励。奖励组件复用共享GetItemTask及真实
背包/装备所有者，Linux/Android各14案例逐字节一致；六个原函数体与指定EXE
字节核对通过。Switch/ARM64仅语法检查。开箱动作、触发、任务工厂和完整
所有者生命周期仍待接线，不代表第一章或整帧验收通过。Apple验证按用户决定
暂缓；见[MACHINE_REWARDS.md](MACHINE_REWARDS.md)。


2026-11-09 Machine任务所有者后续：共享构建、触发、库存条件与实际动作/奖励
组件已组合，Linux/Android 21案例、1,438条逐帧记录逐字节一致；三个原宝箱
的完整任务链及受控库存条件链均通过组件验收。现有提示可独立链接，不再依赖
arena链接顺序。SceneObjects的规范typed对象、实际交互/帧入口、章节事件/
图形生命周期和原版整段对照仍开放。未迁移UI、未构建NRO；见
[MACHINE_TASK_OWNER.md](MACHINE_TASK_OWNER.md)。


2026-11-09 实际SceneObjects接线：type5使用同一场景地址域中的规范typed Machine
存储，复用原播放器并接通Interact/Advance/可见性和实际奖励。Linux/Android
六案例、2,100条姿态/帧记录逐字节一致，三个原宝箱完成；活动开箱及奖励提示
等待中三次librw Engine恢复与连续运行的图像和CPU/资源状态完全一致，已保存
并排及绝对RGB差异图。该对照是librw自身恢复门槛，不代替原EXE整帧验收。
默认ChapterHost已接实际物品背包、角色装备库存、提示和音频服务，并复用PC适配器
的无符号事件集合操作。Linux/Android实际章节三个宝箱与四项活动任务退出测试
报告逐字节一致，Win32事件适配器回归通过；事件跨启动持久化、第一章和完整
多平台目标仍开放。未迁移UI或构建NRO，详见[SCENE_MACHINE_TASKS.md](SCENE_MACHINE_TASKS.md)。

2026-11-09 初始Machine显示：复用PC已有加载顺序及共享显示/触发逻辑，章节先准备
真实服务，每对象在位姿后、世界注册前完成初始显示；不再首次交互或构造后才绑。
14项Linux/Android报告逐字节一致；受控初始自动开箱的三次librw Engine恢复，CPU/
资源及800×600图像完全一致，含并排及绝对RGB差异图。原版整帧/第一章门槛未变。
见[MACHINE_INITIAL_VISIBILITY.md](MACHINE_INITIAL_VISIBILITY.md)。
