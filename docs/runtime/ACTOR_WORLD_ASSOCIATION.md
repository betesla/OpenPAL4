# librw物件世界关联与混合队列

2026-11-08。接续[角色延迟提交](ACTOR_DEFERRED_SUBMISSION.md)。本轮后端支持GOB
进入BSP世界、姿态变化后的关联更新、扇区遍历和逐Atomic延迟提交。章节主循环尚未
启用物件世界接线；不把固定观察点的队列验收扩大为全场景、整帧或第一章验收。

## 边界与数据流

2026-11-08原始姿态入口更新：`ActorRenderer::SetOriginalPose`已让生产原始Clump直接
消费CPK ANM和真实Frame/HAnim缓存；世界注册用对象通知保留动画LTM，实际根变换仍
触发普通Frame同步。新入口下所有14381条关联的成员、顺序、球位模式及120/301队列
严格匹配保存的原版固定观察点。章节仍使用旧共享采样和手工GOB绘制，不能据此宣称
主循环已启用。新工具模式为`all-gobs OBSERVED_CONTROLLER_PAUSE_STATES`；暂停值
来自顶层控制器观察，不按物件名字补矩阵或排序。详见[原始姿态资源](ACTOR_NATIVE_POSE.md)。

`SceneWorldRenderer::AttachActors`接收平台中立ActorRenderer资源，按输入顺序返回不重复的入场句柄；设备包装器拒绝
其它后端/设备的资源，世界层拒绝重复绑定和缺少原DFF的资源。静态环境先绑定，
物件通过后续世界进入操作追加；不重建静态关联或按名字/地址排序。资源绑定持有
原owner，调用者重建/销毁后的旧世界和旧延迟命令仍有有效源数据。

NativeActorResource在DFF加载后、蒙皮绘制Frame重接前，记录实际librw Frame对象链
和子Frame遍历顺序。它是当前资源的拓扑元数据，由空间关联消费者使用，不是
原进程捕获表或额外虚构Atomic。世界球使用当前共享采样Frame、实例矩阵、原局部
球和既有数学兼容接口计算；原Frame脏根顺序决定重新关联次序，扇区链保持prepend。
未进入世界的主角/NPC仍走显式阶段，不能把所有Actor一律绑定世界。

`Synchronize`在物件变换/姿态改变后、相机消费脏Frame之前更新关联；也支持在当前
相机开始后修改物件，再由World.Render在任何几何提交前同步。若调用者让相机先
消费了尚未同步的物件脏根，后端明确拒绝，不默默使用过期空间索引。所有改变的
球与成员先验证再改链。`Associations`按当前扇区成员顺序返回平台中立ID、世界球，
仅在请求诊断时分配，不在普通帧自动导出。

World.Render将可见物件与BSP/环境按扇区顺序交织，逐帧去重、检查相机球裁剪和
调用者可见性，再复用角色原8449绑定、共享排序器及姿态/外观快照。世界层不推进
动画，不从捕获日志读取候选、键或回调次序。原CPK读取/解析仍在C++内存路径。

## 原版固定观察点

原进程71872，canonical EXE SHA256
`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`。
零额度request20确认仍held：completed/granted/callbacks均2，clock5385787；未推进
原版或调用lazy getter。实际GOBAction嵌入控制器偏移复用共享GobAction常量0x1dc，
原Player观察助手新增可选偏移，默认0x170的输出保持不变。

title01的实际动作OT03、时间0.20400004088878632，与主角C01的
0.03400000184774399不同。探针读取CPK的原TAB映射和ANM，用共享采样器产生姿态，
而非把原Frame矩阵回填到产品。实例/相机是诊断的同输入；原版成员/顺序只用于比较。
HAnim Frame插件偏移仅用原进程候选getter机器码只读取证，函数归属仍为review required；
没有重写、复制或把它声称为已匹配的SDK实现。

初次合批关联、绑定姿态的失败保留在`actor-world-initial-comparison.json`。
补齐动作后球和键一致，但初次进入与后续动画更新混在一起仍导致顺序失败，保留
`actor-world-animated-comparison.json`。按真实流程先进入世界，再更新动画并同步后：

- +300混合队列120项候选、逐位距离键、入队及回调顺序全部一致。
- +284环境队列301项继续全部一致。
- 所选环境资源及title01/item008的14307条关联、每扇区成员次序和世界球逐位一致；
  其中两个GOB分别10和4条。原世界中其它GOB仍未纳入此固定点检查。

这消除了上一轮117项主角单独排序时73/74互换的失败；共享排序器/分类器未修改。
不能通过给主角单独补3个原版记录或稳定排序得到这个结论。

## 验证工具

`pal4_actor_world_queue_contract ORIGINAL_GAMEDATA OBSERVED_PLAYER_POSE OBSERVED_OBJECT_POSES NEW_OUTPUT`
真实加载CPK/BSP/DFF，执行物件进入→动画更新→空间同步→世界遍历→显式主角→两队列
flush，导出实际提交、关联和GPU读回。物件诊断文本每行：name、TAB动作别名或`-`、
时间、16个canonical numeric实例分量；没有空间成员或排序字段。
`compare_actor_world_queue.py`用真实manager/Clump身份映射，检查原持帧回执和同钟边界，
严格比较两个队列与关联。它是离线诊断消费者，不参与游戏资源加载。

最终动态测试还覆盖重复进入拒绝、移动/恢复的真实成员变化、相机先消费脏根时的
无变更拒绝及后续恢复，且世界/调用者退出后仍完成队列绘制与资源清理。严格比较器
确认主角126个实际绘制ID（117延迟+9默认）、5个隐藏hook不绘制；六类反例在Python
`-O`下也被拒绝：键位损坏、入队次序、扇区次序、观察时钟、未知owner、隐藏hook误绘制。

23项GL3回归、三张章节图逐字节回归、Linux实际菜单/新游戏通过。Android最新APK
读回一致，实际到Q01/N01，同进程EGL1→2后暂停状态和像素全同，重建后真实单帧绘制
通过；当前章节仍走既有即时角色入口，不称其为Android物件世界路径验收。Switch21项
仅语法检查通过，未编译应用ELF/NRO。图像比较含并排与绝对RGB相减图、不配准；
独立世界队列探针未绘完整GOB/天空/水/阴影/UI，其整帧差异只作诊断，不设整帧通过。

最终构建、动态更新、失败保护、跨平台和图像证据见
`H:/PAL4/artifacts/librw-original-targets-20261107/actor-world-binding-audit.json`。
后续需覆盖其余真实GOB、将游戏侧准备/同步阶段接入章节主循环，再验收完整画面、
动画/阴影/材质差异及实际ARM64性能。UI、Apple和Switch应用构建保持既有范围。

## 2026-11-08 动态离场接口与验证

静态BSP/环境通过`createSceneWorld`建立，Actor统一显式Attach并保存返回句柄；
取消工厂内隐式绑定Actor的入口，避免调用者取不到离场所需身份。`Render`要求每个
存活句柄恰好提供一份外观/可见性输入，输入次序任意；零值、过期、其它世界句柄及
重复输入均拒绝。句柄只用于资源生命周期，不作为候选遍历或排序键。

`DetachActors`先验证整个批次，再移除实际扇区成员、解除脏根注册并释放世界持有的
Actor引用。离场无需先同步待离场的姿态。已提交的延迟命令继续持有自己的旧资源/
姿态/设备租约；调用者可在离场后Build新资源。新入场获得新身份，旧句柄不能移除
或绘制新资源。内部Actor/Atomic槽位复用，存储随同时存活资源的峰值增长，不随
隐藏/显示次数无限追加。脏根注册计数随世界离场/析构回收，未绑定Actor不再承担
世界更新开销。

探针增加256轮进出、旧/重复/跨世界及混合有效无效句柄拒绝、静态关联保持、
无序有效渲染输入、离场后调用者重建再flush。它们是后端生命周期验证，不代表
真实剧情的进入/离场时序已经接入章节。


本轮结果：原版120/+300、301/+284队列及14307条选定关联保持全部一致；生命周期
探针的RGBA与此前通过版本逐字节相同。23项GL3回归和三张章节资源图逐字节回归
通过；Linux菜单/新游戏通过。Android x86_64新APK安装读回一致，实际进入Q01/N01；
同进程EGL1→2，暂停状态和像素保持全同，重建后的真实单帧通过。它仍未在章节中
启用新物件世界接口。Switch21项仅语法检查通过，无应用ELF/NRO输出。Apple环境
按用户决定暂缓，不将EGL或主机编译作为Apple验证。

证据：`H:/PAL4/artifacts/librw-original-targets-20261107/actor-world-lifecycle-audit.json`；
最终生产者、严格比较和图像在`actor-world-lifecycle-final/`，不覆写之前的失败或通过证据。

## 全GOB接线前的真实入场观察

同一原版持帧request22，只读manager全48个GOB及其真实Clump，读取均重复核验。
其中61个Atomic、27个实际有关联、18个GOB有非空世界成员。此观察点48个对象
的关联存在性均与共享Enter条件`active && visible && secondary_model == 0`相符。
这只证明当前非空Clump观察点，不推广到其它场景或空Clump。

不能仅绑定当前Drawable对象：原版type5对象在世界内但通常无普通物件绘制；
15个旧资源清单未覆盖的effect/Jeffect占位Clump当前inactive且无关联，类型不猜测。
后续接共享AddClump/RemoveClump的真实事件，保留一次脚本tick内的离场再入场；
不能仅每帧比较最终布尔值。其它type6动作/时间仍待逐个核对，不把title01时间复用
给其它GOB。原始证据为`original-all-gob-clumps-held22.json`和
`all-gob-entry-predicate-held22.json`。


2026-11-08全物件扩展：18个实际入场GOB的关联/排序核对已扩展至14381条。
动画姿态的原版逐位对照发现了手工采样及Machine遗漏，不能直接将之前选定2个物件
的通过扩大到全部GOB。公开librw HAnim已证明7个Action物件25节点全同，Machine
首姿态四元数的历史分叉已由后续slerp修正消除；初始Frame同步与后续HAnim更新的
世界缓存/关联次序仍需接入真实生命周期，真实章节接线保持待完成。详见
[原始GOB的librw HAnim数据流验证](ACTOR_NATIVE_POSE.md)。
