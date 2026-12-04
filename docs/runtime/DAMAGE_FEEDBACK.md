# 场景伤害与掉血数字

`giEnableSTS`（脚本服务231）经共享ScriptStatusMode和426B70进入状态小游戏；状态计时和
失败分支调用共享426910。便携适配器读取真实PlayerRoster的HP与最大HP，使用原属性
setter更新PlayerProgress和ScenePlayerCombatSource，避免下一次进入战斗时读取旧HP。
原伤害规则保留最低1点生命，并不由绘制器重新计算或覆盖伤害结果。

`ChapterDamageUi`持有四个玩家的反馈队列。记录、添加、更新、过期和析构复用原
AnimationEventQueue；字体与文本布局使用UiTextImageOverlay，动画复用
UiTextImageAnimation与4274B0。原RoleHpDec字体直接从ui.cpk读取，数字通过实际CEGUI
字体绘制；没有用平台字体替换或离线图片缓存。场景玩家更新阶段推进动画，绘制不推进时间。
退出游戏会先清理实际队列，避免数字残留到下一次游戏；显示owner析构时撤销ChapterHost借用并清理队列；图形上下文失效后明确拒绝继续绘制。

投影owner必须在扣血前可用。当前实际相机的匹配数学边界尚未闭合，未接可用的真实投影时
会明确报错，避免先扣HP再发现无法显示。原player+F4来自mode0资源包围盒maximum Y，
当前便携路径读取实际actor bind box；动态缩放／资源刷新后的等价性仍未验证，不能改用
包围球半径或固定角色高度。

## 本批验证

Android原资源EGL测试通过：缺投影时HP不变；受控投影下调用真实共享伤害算法，两次投影
调用、HP／战斗源同步、RoleHpDec GPU像素、队列自然到期均通过。测试actor使用显式单位
矩阵几何，投影固定为(400,300)，这是资源与数据流合同，不是原版相机／自然剧情等价验收。
下图是实际测试输出的800×600帧；黑色是测试背景，不代表游戏场景。

![原字体掉血数字资源探针](H:/PAL4/artifacts/android-mainline-wave17/tutorial-output/damage-feedback.png)

命令、二进制SHA256及退出码见
`H:/PAL4/artifacts/android-mainline-wave17/cegui-results.json`。没有进行新的PC原版同输入画面
对照；后续自然流程验收仍须附PC／Android并排图和绝对RGB差异图。
