# 跳过战斗 · 0.1.5

原作者：Aither · [原作说明](https://gitee.com/aitherbunny/pal4-battle-skip/raw/v0.1.5/README.md)。这是使用 VK 公开规则的独立移植，不含原 DLL，不代表作者签名。

需要 pal4.base 与支持 `vk.interaction@1` 的 PC/Android MOD 构建。在管理器启用本包；同一规则键仅选择一个提供者。建议重启后体验。

测试及录制工具，可能降低游戏乐趣。原生战斗开场、行动或主指令时按 Esc、安卓返回键或点「跳过战斗」，确认后按四等胜利走游戏结算；取消或再次按 Esc 继续。子菜单和选目标时保留原返回。开场确认会等原战斗进入可结算阶段。不接管其他 MOD 的独立战斗框架。

验收：开场取消、主指令确认、技能和目标页 Esc 返回，观察 `interaction combat native victory rank=4`、实际等级和奖励；下一场正常结束应无等级覆盖。
