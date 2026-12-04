# 共用确认键控制器

SceneInteraction已接入ChapterHost自由控制循环。安卓“交互”按钮/E/空格/手柄A与Switch A传入同一按键入口；真实剧情交互尚未验收。

## 处理规则

复用原425430/PalActorControlInteraction，确认键映射到secondary附近选择入口，依次尝试NPC、GOB、类型5机关。触摸射线选择未绑定。NPC/GOB/EVF各用独立数值句柄域；不截断宿主指针，不模拟原STL树。

Advance接收按键电平，按下沿生成一次原输入；持续按住不重复搜索，释放沿清空原words20～22。blocked会清理目标并记住当前电平，避免关闭模态窗口时把仍按住的按键当成新输入。切场应先销毁控制器，再释放其借用的场景及脚本服务。

调用者传入已验证的bind/world球半径和当前角色索引。原words19是当前角色索引，不是“提示已读”标记。GOB的validfor为1/3且与角色不匹配时，复用原425D60提示门控；只有处理器允许后才调用物件。提示文字、窗口与声音由窄接口提供，不能通过返回true跳过限制。

`SceneInteraction` 借用 `ActorController::OriginalState` 的同一个可写对象，425430直接读写其words19～22；不再持有第二份控制器状态。控制器选中角色令牌是索引加一，入口同时验证调用者提供的 `PlayerRoster::ActorIdentity` 与该索引对应；不同句柄域不能直接当原地址使用。NPC/GOB/EVF目标仍由本交互owner的局部句柄解析，其他消费者必须经过该owner。切换控制角色时按原 `PalActorControlScene::SetActor` 清除words20～22。隔离测试也须显式提供所拥有的控制器或共享状态。

NPC脚本通过现有ISceneEventScripts读取原世界CSB、检查活动上下文并压栈；普通GOB和机关分别复用已验证的对象回调。其他GOB交互类型仍明确拒绝，动作重置与存档点尚未绑定。

## 已验证

主机scene_objects与legacy_interaction合同通过。合成场景同时提供NPC、物件和机关，覆盖优先级、按住不重入、释放清理、模态恢复、错误角色显示原提示/音效且不执行物件、匹配角色正常交互。NPC Atomic许可必须显式提供。

同一scene_objects合同已通过安卓模拟器的独立原生执行。工具目标为gob_collision_probe工程中的scene_interaction_contract，不依赖游戏资产，也不修改正在运行的应用。Android ARM64/x86_64构建通过。

## 章节接线

ChapterHost在自由移动前处理交互；对白、教程、媒体、脚本行走等既有模态规则统一阻断。按键短按保留到下一帧；关闭模态窗口的按键不会同时触发场景交互。切场先释放控制器，再释放其借用的NPC/GOB/EVF及碰撞资源。

自由控制通过 `HandleChapterControllerInteraction` 校验控制器状态、选中角色和真实场景 owner 后，每帧至多调用一次同一个 `SceneInteraction::Advance`。这接通了交互消费入口，但不是完整的 0x424EC0 派发：活动特殊组件明确报错，指针和射线服务仍未绑定。

提示服务读取用户GameString缓存265/266，经同一音频命令队列播放原WA05；提示按原1秒时长关闭，不作为教程模态窗口阻断移动，见[交互提示](INTERACTION_HINTS.md)。

已完成主机合同、原资源字典/布局核对与两平台构建。安卓新版已安装并进行独立提示预览，未自动开始或推进剧情；仍需手动验收教程关闭后移动、返回小木屋取弓及洞穴流程。C07已补齐，C08/C07原资源独立动作链与98/99物品服务已验证，见[背包](INVENTORY.md)。func2002后续服务220及真实剧情仍待完成，不能将这些独立验证称为取弓通过。
