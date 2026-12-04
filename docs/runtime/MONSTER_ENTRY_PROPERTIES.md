# 怪物场景接管时的属性初始化

2026-11-08。本轮接通的是原版怪物入场的CollisionActor属性阶段，尚不是完整入场。

## 原版依据

GameArenaSceneRuntimeLoader的怪物回调为0x51BC60。该回调最后调用0x4441A0，后者
先清理实际+0x564成员，再安装0x444320、0x444330、0x7E1840、0x444390四个回调，
最后通过成员虚表调用放置接口：tree为当前场景树，radius参数为0x41873333，
输入位置为三个零词，face为0，property按位来自对象+0xDC。
不能用对象的当前世界位置替换这个零向量，也不能只在外层状态中写入回调。

活动IDA、磁盘原PAL4.exe及原版运行进程的入场回调、属性函数及其纯函数闭包共9个
完整函数字节一致。原版进程只读。证据根：
`H:/PAL4/artifacts/librw-original-targets-20261107/monster-entry-properties-20261108/`。

独立Win32工具在自己的进程映射用户EXE代码，不执行其入口，不解析/调用Windows
导入，不修改游戏文件或原版进程。实际调用原0x4441A0及其直接调用的清理、setter和
三词复制函数；只捕获最后一次放置虚调用。1024组完整BaseObject输入/输出、最终
虚调用的全部参数及返回值与现有共享实现完全一致。Linux x86_64再回放同一记录。
原指令仅用于开发验证，不进入产品。最终虚调用被捕获，不能据此宣称原导航算法
或原版整段游戏时序已验证。旧接口名ConvertZeroToInt64在这里实际返回三词零向量。

## 数据流及层次

SceneActors在完成全部候选校验后接管每个实际MonsterSceneActor；接管调用其
MonsterBaseMotion::InitializeCollisionBinding，再交给拥有实际CollisionActor的
SurfaceMotion。SurfaceMotion通过既有BaseObjectPropertyCallbacks执行原调用次序，
清理、回调setter和Place均复用既有共享实现；地面选择/投影使用同一CollisionSurface。
树的适配器内token仍为1，不把原PC指针或GPU句柄写进上层对象。

BaseObjectPropertyCallbacks的源文件从arena库移到world库，与实际CollisionActor及
SurfaceMotion同层，避免world反向链接arena。arena调用者继续通过已有world依赖
使用它，不重复编译实现。没有添加平台渲染API或UI接线。

初始化保留路径哨兵、原对象与原生资源所有权，不推进动画/脚本/随机时钟；manager
的位置和根节点不因零向量放置而被改写。清理后可在明确调用点重新初始化；失败或
重入时拒绝继续使用。图形退休/恢复不会调用场景接管，因此不会重放此初始化。

一个后续候选初始化失败时，构造中的SceneActors开放已接管成员的关闭路径，再
由原所有者按依赖顺序释放，避免部分接管后析构被“场景仍使用中”保护阻止。
实际M01测试覆盖第二个候选图像被覆盖时的拒绝，以及先前候选的helper/transform
资源全部释放。

## 验证与边界

CPU合同检查四个回调、+DC参数传递、哨兵保持、根位置不变、离场后Stop不恢复旧
状态、显式重新初始化及关闭后拒绝。原CPK M01完整构造测试检查8个实际实例的
绑定、共享活动/视锥调用、任务与关闭，以及部分构造失败/重试。另运行原M01
碰撞/淡出合同及ChapterHost原CSB/资源恢复合同。最终结果及源文件哈希以证据根的
production-audit.json为准。

构造/视锥组件合同显式采用受控mode0；碰撞/淡出合同通过正式身份域创建mode1，
逐个检查实际8个实例的模式与四个回调。两者均为原CPK组件测试，不能作为原版
运行场景世界成员或完整游戏时序的证明。

完整0x51BC60中的相机、附属效果、Clump/Atomic/Material消费者仍需接通；mode1
不应强制加入世界。正式ChapterHost的PrepareArenaGameplayOwners仍通过原有
ValidateArenaGameplaySupport门槛拒绝未接通的非空怪物场景，本轮没有用空列表或
测试服务绕过该门槛。原CPK M01组件测试不能冒充安卓洞穴实际玩法或第一章验收。
完整原版同帧画面、Switch/ARM64设备及Apple平台验证继续开放。

后续消费者复核确认：0x6664A0是需要次级Clump/灯光的阴影相机路径，当前
ActorResourceFrame明确拒绝此资源状态；不能当作普通相机开关补一个标志。
0x663360对应已有8450距离包装，0x66CCC0对应8452视锥结果缓存包装，完整链尚未
接通。检查同时发现Actor距离点变换保留旧分支，已另行修正并验证，见
[角色距离点变换](ACTOR_DISTANCE_POINTS.md)。

## 重复执行属性指令对照

工具位于`tools/portable/base_object_callback_probe`，目标
`pal4_base_object_properties_probe`。在Win32构建中传入两个参数：用户原EXE路径、
新建的二进制结果路径。在Linux构建中传入该结果路径，即回放原指令产生的输入、
完整对象输出、放置参数及返回。它与同目录已有的路径/位置回调工具分开执行。
EXE散列及原函数完整字节证据必须一起保存，不能把任意版本EXE的结果混为同一基线。

本轮最终结果：CPU相关21项通过，原CPK M01完整构造/部分接管失败及碰撞淡出合同
通过；Android x86_64 APK编译通过（本轮未安装/运行），Switch5个生产源文件语法
检查通过（不生成ELF/NRO）。Apple按用户决定暂缓。ChapterHost使用新输出目录
执行资源恢复对照；完整结果见production-audit.json。
