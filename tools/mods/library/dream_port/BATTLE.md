# 随身视角：战斗跟拍与瞄准

复用 vk.camera.provider@1 的 director，不增加第二个镜头、出招脚本或可写队列入口。
prepare/editions 从已批准版本的 main.ts 调用 battle.upgrade_battle(source)，
只替换经过摘要检查的 fight 段；转换后重新签包，旧签包不会自动改变。

## 通用输入与归还

仅战斗帧新增 combat.schema=1。它是上一轮渲染完成时的值快照，和 acting、phase、
health、hurt 及 battle 模型 slot 对照。encounter 是本进程战斗序号，每次变化必须
清空观察者及转头状态；valid=false 或实体不全时返回 {yield:true}。
slot 仅当前战斗有效，不是角色编号；roles[slot] 才是玩家角色编号。partyOrder
按参战顺序，enemyHp 只收录实际登记在场怪物。manual 表示近期手动取景。

- mode=action 时取最新活跃父任务的 acting、kind、stage，combatTarget 为任务本身的
  主目标，无明确目标则 null。没有展开群体受击者，也不从掉血者或最近敌人推断技能目标。
- 没有活跃出招时，mode 依次选择 select（selecting 发令，selected 为通过当前命令校验
  的高亮，亦为 combatTarget）、reaction、command（command 为当前接受输入者）、idle。
- wounded 是本轮有效 Wounded/QuickWounded 实际承受者集合，独立于 mode。
  头关节采样成功才提供 heads[slot]；闪避、格挡或仅 HP 下降不是受击证据。
  帧间完成的极短任务未必出现，不积压重播过期事件。
- 返回 {slot,target,aimSlot,aimHeight} 时，slot 为观察者，target 为兼容旧宿主的
  世界坐标。可选 aimSlot 为另一在场存活实体，按出图时根坐标加垂直 aimHeight
  跟随；失效不沿用旧对象。转头和群体中心只需 target。新战斗首个快照就绪前归还原镜头。

## 作品行为与验证

对照作者 combat_focus.cpp 的命令与出招者选择、actor.cpp 的群体中心和队友受击转头，
保留包侧主角范围，敌方行动沿用最近有效队员视角。单目标跟踪和手动控制为 VK 适配；
PC 中键拖动或触屏拖动，手动后 1.3 秒内不抢镜，空闲时循环切换。没有改伤害、
选中对象、技能或存档。旧宿主没有 combat 时只能退回旧的 HP 差等弱证据。

1. Node 24 + Python：在此目录运行
   `python -B test_battle.py --original <转换前0.5.1的src/main.ts>`；
   合并对话转换并重新签名后运行
   `python -B test_battle.py --root <启用此包的资料库> --host <pal4_mod>`。
   两者共享输入向量，前者不代表签名包或渲染通过。
2. 运行 view_layers_tests.cpp 所属测试，以及
   `pal4_combat_start_owner_contract <原版gamedata> <实录请求.xml> [seed]`，
   后者检查真实命令高亮、确认后清空及父任务主目标。
3. PC 与 Android 开发私有档用同一签名资料库进双敌战斗。切换两个高亮，确认普通攻击，
   再试法术、特技、治疗队友、群体攻击、敌方出招及队友受击，拖动视角后换战。
   对照 runtime.log 的 camera.combat（选中/出招/反应）和 camera.combat.lens
   （实际选取的观察者与跟踪对象，tracking=0 表示固定世界点），用画面确认镜头从己方
   看向所选目标、敌方不接管眼位、短暂回看后归位、退场不残留。日志仅证明选择，
   不能替代出图。关闭该包重跑相同操作，确认原生镜头与操作不变。
