# 怪物资源的原生根节点事件

2026-11-08。正式怪物准备资源现在同时提供动画和根节点消费者。实际资源初始化及
MonsterBaseMotion 已有的位置/旋转提交点驱动 librw Frame；正常 Draw 读取同一份
建模矩阵，不再调用 SetInstanceMatrix 覆盖原生根。世界入场/离场仍未在此完成。

## 分层与原有调用链

`MonsterRootConsumerFactory`、`ActorRootEvent` 和矩阵缓存只包含共享C++类型。
SceneMonsterInstances、资源/运动代码均不包含GL、SDL、EGL或librw头。
StageMonsterSceneRuntime 复用已有 MonsterRenderResources，在同一实际实例的原生
ActorRenderer 上取得独占根消费者；CPU模型共享不等于GPU层级/根/时钟共享。

初始化仍调用已有 GameResourceManager 的 CalculateBoundingBox、FinalizeClumpLoad、
UpdateClumpTransform 和 UpdateClumpRotation。PoseRuntime将这些调用真实发出的
identity/scale/rotate/translate/update-objects顺序转发给消费者，绝不根据最终位置
推测或在绘制时重放初始化。建模矩阵来自库回传，不主动查询LTM改变缓存历史。

后续位置/旋转仍由原 MonsterBaseMotion 的 TransformCommit 所有者处理；角度规范化、
状态字段和运动规则保持原调用点。根重建复用现有 RebuildActorRootFrame，进一步
调用共享 GameResourceManager::RebuildClumpFrame，不复制私有RenderWare数学算法。
位置更新保留 `update_objects=false`，旋转为true。已有包围盒/球更新使用该实际矩阵；
不声称本轮完成了所有包围球、阴影、附着资源或与原EXE完整运动状态的逐位验收。

提供原生根工厂但返回空消费者会失败，未初始化根禁止被当作有效实例矩阵读取。
纯CPU调用者仍可不提供图形工厂，沿用既有CPU适配；正式librw准备入口不以此回退。

## 退休与恢复

根事件是同步实例操作；回调期间拒绝递归根操作和图形退休。SuspendGraphics 同时
分离动画与根消费者并冻结运动，释放其旧GPU租约，保留实际CPU所有者与根矩阵缓存。
已经借出的实例适配器在退休期间调用会失败，不会访问旧设备。

RestoreRuntimeState先恢复全部实际Actor检查点，再准备全部动画/根候选消费者，
确认完整后一次发布。缺失根工厂、第二个候选失败或递归恢复均不能发布部分资源。
恢复不重放位置/旋转、初始动作或Frame事件；缓存与实际恢复的原生根保持原历史。
绘制时独占根租约也会拒绝潜在的 SetInstanceMatrix 回写。

## 证据与边界

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/monster-native-roots-20261108/`。

- M01/M02原CPK共20实例、五种实际模型，受控动作、原点和拟合相机夹具完成。
  测试额外经过 `(17,450,-23)` 旋转和 `(3.25,-7.5,11)` 位置，再返回观察位置。
- 20组单实例/真实共享渲染分派的恢复前后RGBA全部逐字节相同，附双图和绝对RGB差图。
  部分候选失败/重试、原生/全局Frame状态、CPU播放器和距离owner身份继续检查。
- 880次实际根事件交给独立Win32匹配SDK的公开RwFrame接口回放：10560个矩阵数值
  分量逐位相同；加上每矩阵四个规范化齐次项，共14080输出词相同。原始SDK Matrix
  padding/metadata不计作数值等价。该SDK仅为开发对照依赖，不进入产品链接图。
- 根消费者CPU合同覆盖未初始化拒绝、回调中退休/递归拒绝、旧GPU引用释放、退休后
  调用拒绝、缺失恢复工厂、部分根候选失败和成功恢复。其它结果见最终审计。

此处SDK验证的是实际发出的事件及其库数值，不单凭它认定事件与原EXE整段时序完全
相同。原版全帧同姿态、实际世界成员/完整混合队列、非空玩法owner与第一章仍待验收。
图形/Android/Switch的最终范围以 `production-audit.json` 为准；Switch不构建NRO，
Apple环境按用户决定暂缓。UI不迁移。

后续入场核对确认+0x18为资源提交模式：值1走显式绘制，原共享回调不会AddClump。
不能把所有怪物/角色都强制加入世界。该检查同时发现并修正了正式NPC遗漏mode1的
问题，见[NPC资源模式](NPC_RESOURCE_MODE.md)。

离场后运动所有者保留旧CollisionActor绑定的问题已改为由真实SurfaceMotion清理并
发布，避免后续Stop覆盖离场结果。详见[怪物离场碰撞所有权](MONSTER_COLLISION_OWNER.md)。
该修复不关闭上述完整入场/第一章门槛。
