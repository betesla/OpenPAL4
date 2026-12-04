# 8452 原版状态与消费者边界

2026-11-09整理，生产接线尚未完成。共享游戏插件已存在于
`game/core/compat/rw_plugin_8452.cpp`及对应头文件，后续应复用，避免另写插件算法。
证据为`q01-live-route-20261108/original-8452-state.json`，位于
`H:/PAL4/artifacts/librw-original-targets-20261107/`下。

本轮只读原版两个进程的480个真实NPC Atomic，多次读取稳定；未调用游戏函数、
未发送输入。实际插件偏移来自全局0x8C705C，为216。

| 场景/角色 | Atomic数 | 当前状态 |
| --- | ---: | --- |
| N01 MN001 | 9 | 回调66CD70，active=1，frustum=2，保存回调663470 |
| Q01 MN002 | 198 | 默认回调77F7E0，active/result/saved均0 |
| Q01 MN003 | 18 | 同上 |
| Q01 MN004 | 215 | 同上 |
| Q01 MN001 | 40 | 6个663970、34个默认回调；active/result为0，saved仍663470 |

因此inactive不能证明资源从未绑定，Reset也不能清空全部三个字段。
诊断遍历原先128上限不足以读取真实198/215 Atomic模型；核对原版Clump遍历
0x77FEF0（哨兵+8、Atomic链接+64、回调返回0终止）后诊断上限改为1024。

IDA调查的实际8452渲染回调是0x66CD70：取活动相机及Frame LTM，必要时更新
插值包围球，将局部球心变换到世界，半径不变，缓存视锥分类，再继续保存回调。
它本身不因分类跳过后续绘制。此处未新增完整函数字节匹配证明。
663360安装8450距离包装；66CCC0安装8452包装。
6664A0是需要secondary Clump/light的阴影相机阶段，不能伪装成普通相机标记。

真实消费者为NativeMovementSecondaryHelpers::QueryCollisionData调用8452.QueryClump，
属于PalMovementSecondaryChild。怪物GridManagerMembers::SecondaryElements是另一套
障碍列表，不能因名称相似就把8452接入ReadMonsterSecondaryObstacles。
后续必须保持真实owner/消费者和原生命周期，不能以镜像缓存或空障碍替代。

## 2026-11-09 原指令合同补证

上述“未新增完整函数字节匹配”保留为先前调查范围；后续独立工具
`tools/portable/atomic_frustum_oracle/`已经按活动IDA核验十个完整函数体，
并以全EXE SHA256固定原文件身份。实际执行的是私有映射中的原游戏指令，
不加载原DLL、不运行WinMain、不修改或推进两个持帧原版进程。

6,010条完整状态、返回值和边界调用记录在Win32原指令/共享实现、Linux重放及
Android x86_64模拟器重放中全同。包含3,840条受控Atomic输入、729个三Atomic
查询、1个空Clump查询及480份真实观察状态派生的1,440次隔离调用。
真实观察派生输入不是原版事件历史；不可把它们表述为480条真实入场流程。
QueryClump实际执行原SDK77FEF0链表遍历，包括可见/未激活先出现的提前停止，
全拒绝及空列表。Reset误清saved的变异副本被拒，生产源码未改变。

渲染合同使用明确捕获的四个库边界；验证调用顺序、参数、球心原地变换、半径
保持、缓存分类和继续回调，不在此重验SDK几何算法。Android工具及原版记录
传输后读回SHA全同；没有重启APK。详见工具README与证据根
`H:/PAL4/artifacts/librw-original-targets-20261107/atomic-frustum-contract-20261109/`。

生产librw8452接线仍开放：SceneNpcs的ProcessAtomicsFinal目前只设置render_bound，
而正式绘制在Camera begin前批量Evaluate距离外观。原版8452在渲染回调取实际LTM、
缓存分类后继续8450/8449包装；接线须先恢复逐Atomic真实提交点的外观消费顺序，
再由实际SceneObjectResource管理绑定、Reset与上下文检查点，并接真实移动消费者。
不能仅增加render_bound镜像、在绘制尾部补分类或把查询接到怪物Grid障碍列表。

后续生产修改已完成上段的前置提交点调整：正式主角、NPC、场景物件及怪物通过
平台中立ActorAtomicContext按需读取实际资源矩阵/相机，在各Atomic入队前执行共享
8450，并冻结该Atomic自己的材质。旧的提前批量Evaluate已从这些正式入口移除；
详见[逐Atomic外观消费](ATOMIC_APPEARANCE_CALLBACKS.md)。当时8452绑定、Reset、
图形检查点和真实PalMovementSecondaryChild查询仍开放。

2026-11-09后续：实际NPC/GOB资源的8452绑定、Reset、逐Atomic渲染分类与图形
检查点已接通；复用共享游戏插件，状态由实际librw资源所有者保存。这是后端显式
游戏回调阶段，不是安装原x86布局或原函数指针。真实移动消费者及怪物入场绑定
仍开放，不能宣称第一章或整帧等价。见[原生8452接线](NATIVE_ATOMIC_FRUSTUM.md)。
