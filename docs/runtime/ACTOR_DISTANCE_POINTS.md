# 角色距离回调的原版点变换

2026-11-08。检查怪物入场消费者时发现，AtomicDistanceInstance对静态环境已调用
rw_math::TransformPoint，但Actor输入仍用另一套左结合加法。角色、NPC、怪物因此
可能以不同的世界球中心进入同一8450距离裁剪/淡出规则。

## 原版与失败证据

原0x663590通过公开RwV3dTransformPoint（0x75E500）转换Atomic+28的局部球心，再
减去相机位置。当前原版持帧进程的rwEngineInstance+rwVectorModuleOffset+8实际
指向0x776E90。三个完整函数的活动IDA、原EXE磁盘与原版进程字节全同；所有观察
只读，未发游戏输入、帧额度或调用原版进程函数。

对131组已保存的真实Actor输入，独立Win32工具在自己的映射中执行用户原EXE的
0x776E90；对齐和非对齐矩阵两条分支均与已有SDK结果完全一致。原版输出随后作为
实际AtomicDistanceInstance消费者的逐位输入对照，并非只验证独立数学函数。

修复前真实距离回调的393个坐标分量有2个不同：case0/x为1092234716而原版为
1092234717；case1/z为1061001164而原版为1061001163。两项均为1 ULP。
原始数据、旧回调输出及失败记录保留在证据根的original-points.bin、
red-centers.jsonl与red-verification.json，没有覆盖成通过结果。

## 修复及观测

删除Actor/Clump来源间的original_point_math分支与Actor私有点变换表达式，两者
统一调用此前已授权、已验证的rw_math::TransformPoint。它保持原SSE加法分组
`(z+y)+(x+translation)`，而不是左结合求和。不新增RenderWare私有算法，不修改
8450裁剪、淡出、颜色、碰撞许可或场景队列排序规则。

按需WriteReport新增last_center_samples：每个Atomic记录实际CalculatePosition
产生的三个binary32位值及该Distance实例的局部采样帧号。帧号0表示从未查询；关闭
距离优化或本帧未访问该Atomic时保留旧采样，不能把它当成当前游戏全局帧。热路径
不额外变换、分配、读回GPU或写日志，只记录已有结果。不改变调用者原有的报告触发
频率，JSON仅在WriteReport被调用时生成。

既有atomic_distance_tests新增显式输入/新报告文件模式，复用同一生产类，不写
第二套裁剪实现。测试还检查关闭优化不伪造采样、未访问的Atomic仍为未采样。
Android复用已有pal4_android_atomic_distance_contract目标，保持独立于普通APK。
Win32原指令工具新增`EXE --points INPUT NEW_OUTPUT`模式；仅用于开发，不进入产品。

## 验证边界

修复后Linux实际消费者的131组/393分量逐位一致。CPU相关22项通过；其它GL3、
Android与Switch的最终执行结果以证据根production-audit.json为准。

最终Android x86_64模拟器复用同一生产静态库，普通距离合同通过，131组/393分量
也全部逐位一致；额外验证关闭优化与未访问Atomic的采样历史。辅助程序、libc++与
输入文件传输后读回全同，不重启正在运行的游戏。Android APK构建成功，本轮未
安装该APK。GL3合同22/23通过，仅历史117像素门槛失败，三张章节RGBA与上一轮
生产结果完全一致；实际ChapterHost恢复前后也完全一致，均生成并排与绝对RGB差异图。
Switch一条实际生产源文件命令语法检查通过，没有生成ELF/NRO。

此处证明相同矩阵和相同局部中心输入的原版点变换一致，不证明生产LTM生成、完整
原版同帧画面、所有距离边界或第一章已通过；也没有据此宣称可见画面或帧率已经
改善。完整怪物入场的相机、附属效果、几何和其余插件消费者仍需接通。
UI不迁移，Switch不生成NRO，Apple平台按用户决定暂缓。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/actor-distance-point-20261108/`。

2026-11-09后续：上文“本轮未安装”保留为当时记录；该APK现已实际安装并读回全同，
正常新游戏至Q01、真实短距离移动及实际EGL恢复通过。该运行不替代原版相同输入
轨迹或整帧验收，详见[青鸾峰正式基线](ORIGINAL_Q01_RENDER_BASELINE.md)。

2026-11-09正式消费者后续：既有共享点变换现通过逐Atomic同步回调获取真实原生
生产者的LTM/当前相机，不再在正式角色绘制前批量拼接模型与采样矩阵。
新旧数值入口对原版131组点语料的报告全同；关闭优化不调用getter，未访问
Atomic保留历史。数值姿态诊断夹具保留明确的后端适配。平台、生命周期和图像
范围见[逐Atomic外观消费](ATOMIC_APPEARANCE_CALLBACKS.md)，不替代原版整帧或第一章验收。
