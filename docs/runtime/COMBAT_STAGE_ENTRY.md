# 战斗入场接线

2026-11-05 wave12：新增Player原资源入场／世界组合合同。
`JoinPlayer(actor)`只读取真实Roster条目的position，外部不能覆盖阵型序号；
缺失、错事件或错mode的Player场景订阅必须在激活缓存及添加stage成员前拒绝。
单人条目位置1与受控双人队伍实际条目位置6均有覆盖；后者按共享原版逻辑保留NaN位置，
不添加坐标修正。该合同仍使用受控相机／阴影／装备激活接收者，不能作为可玩战斗验收。

`CombatStageEntry` binds the existing model roster and owns the Monster stage
list. It invokes the existing `CombatMonsterModel::JoinStageAndScene` shared
531720 path: restore HP/MP, refresh the actual model, then synchronously dispatch
`me_join_stage` and `me_join_scene` through `NativeScriptEventRouter`. The owner
subscribes mode 2 to `me_join_stage`, `me_leave_stage`, and `combat_over` in the
original order. Duplicate stage entries and first-match removal follow
533950/53B580; combat_over is the original 57B8D0 return. Roster mutation is
rejected while the stage owner is bound. Event payloads are shared registry
IDs; Player, foreign and retired IDs are rejected by the Monster subscriber.
Each stage occurrence retains its registry actor independently; removal of the
first occurrence releases only its corresponding lease.

Player `re_join_stage` and `re_leave_stage` use a separate mode-2 list and
independent leases; `JoinPlayer` and `LeavePlayer` invoke the shared Player
stage lifecycle. A mode-3 world consumer receives the actual current cached
child during each synchronous scene event. Leave traverses every real cached
child and retains world membership while moving each child out of view.
Player entry takes its formation position from the registered roster entry and
checks the actual `re_join_scene` mode-3 subscription before activation.

The stage owner refreshes the monster's shared pool binding directly. The
supplied service must provide a token for the real
mode-3 world scene subscriber on the same router. The token is checked against
its actual event name and mode. [CombatWorldScene](COMBAT_WORLD_SCENE.md) now
owns that subscription and actual resources/members; actual camera/shadow/hand
activation services remain separately required. A stage entry may exist after a later scene event throws,
matching the synchronous order; leave it through the real event route before
Close. Destroy the stage owner before its roster, and explicitly Close only when
the stage list is empty. This is not full 52CFD0 entry, Player 538BC0, effect
attachments, combat update, or a playable battle. The original-data test uses
M01 2500 and controlled event receivers; it does not validate a world renderer.
