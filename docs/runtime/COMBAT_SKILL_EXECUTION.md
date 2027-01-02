# Portable Combat Skill execution

`CombatSkillExecution` binds the shared `SkillSystemDispatch` callbacks to
registered Player and Monster model owners. Construct the `CombatSkillSystemOwner`
first, then create the execution adapter; register each later actor after its
stats are bound. Destroy
the adapter before the SkillSystem, models, or `CombatActorRegistry`; it retains
each registered actor while its property-chain owner is live.

## 苏合通窍：致命伤与复活

- 特技 5516 通过 7416 把限时技能 7432 挂到选中的队友或自己。7432
  写入状态 5（`EAST_F`），不是立即加血，也不是修改存档中的角色属性。
- 原版 `ActorManager_ProcessPropertyAction4`（0x52ED50）在准备写入死亡
  状态 3 时，先检查状态 5 是否为 1（0x5853F0）。命中后按顺序清除状态
  （0x585400，虚表 +180）、以当前精上限回填精、派发 `ae_revive`、
  按 ID 移除 7432 并重算属性。外层扣血通知仍报告原请求值。这个过程
  不应先派发死亡或换人，再把角色拉回场上。
- 实战属性链对扣血和直接死亡事件共用该分支；保护、反弹、锁血等在
  伤害确定前处理。战斗会话负责把复活事件交给统计系统，角色模型不
  持有技能系统。仅在真实属性链执行，不在选人或 AI 预演时修改目标。
- `combat_skill_execution_tests.cpp` 覆盖自用、给队友使用、首次致命伤
  的通知顺序、二次致命伤、直接死亡事件、五回合自然过期和无特效宿主
  时的移除。实战回归点：M03/3，剧情 110400，敌组 m03-01-11，柳梦璃
  使用该特技后承受致命伤，确认满精、仍在场、能继续操作并返回场景。

## M10A 酒仙翁：收酒倒计时失败分支

M10/1、61002，原版脚本 2004 在倒计时结束时恢复队伍并触发 M10A
（2530、2585、2530）。后续异常样本中有 6 份指向 `H_B07_X02_1`，
技能 17079，回调 0x581430。不能用收齐酒的成功路线验证。

7808 → 17106 在试算 17079 时进入 9136，读取副本当前属性（+0x154）
的事件 59。未免疫时触发 17011 → 17001 → 17006，内层 9000 也需要在
副本中运行概率判定。原版临时接收器 0x8430E8 的 +264/+268 是技能方法，
并非空通知。共享 `CombatSnapshotBranches` 让移植版与 RW 版各自解析
副本句柄，按原顺序消耗随机数，不向真身重复扣精、加状态或发送免疫事件。
未知回调仍报错。原版数据合约同时检查普通目标与仅当前属性免疫的目标。

PC VK 独立存档副本把剩余时间 2767 秒缩至 4 秒，种子 16482，由原脚本进战。
旧版复现相同异常；修复后正常承伤到战败，另开测试保血打赢后返回场景。
后者用于检查战斗结束及剧情衔接，不表示普通阵容必胜。

## 连击、解眠与冰蛤召唤

用原版数据运行 `pal4_combat_skill_execution_contract <gamedata>`，覆盖下列三条链路。

- **FUNCTION 9110 / 0x5803B0（5768112）**：原版对第四参数调用 +54h，
  将首参数截断为整数后加到接收者的当前计数 3；不是基本属性 3，也不是 HP。
  玩家与怪物均可写入，普通与快速攻击在各自的 transition 中扣除此计数。
  17103 加 1，7692 → 7693 加 3；复制体试算不得提前修改真人。
  实机可装备注灵「连击」（配方 8070）的剑反复普攻，命中后按 30% 判定
  7019 → 17142 → 17103。单凭地图或闪退截图不能确定触发的是哪条链。
- **FUNCTION 9001 / 0x57FDF0**：读第四参数 +154h 上的事件，匹配后由第三参数
  调用 +108h（0x5897F0）立即施放子技能。不能复用 9000 的 +10Ch 挂载流程。
  在战斗中由另一名角色给处于眠（7315）的队友使用天心葵（3052），
  7254 检查事件 40（EAST_B）等于 4 后执行 7344，清掉对应状态组；
  同组其他状态（如 7313）不应解除。回归用三个独立角色：怪物施加状态，
  一名队员对另一名队员使用道具。直接读取原始 3052 的技能，保留受术者模型和
  17064 特效，并检查清除后状态值及技能列表一致，施术者未挂载清理技能。
- **FUNCTION 9115 / 冰蛤（2701）**：AI 24 的指定技能分支（AiProperty 769–772
  的 APA_SKILL_RATE 为 0.2）可选 5842 → 17022，己方未死亡数量含自身
  不超过 2 时才发出 1 只蟾王（2709）的召唤请求。普通召唤 5840 → 17021
  的上限是 7，召出的仍是冰蛤。20% 是对应分支选招的概率，不是显示招式名后
  再判一次成功率。5842 未指定动画，默认请求 `z03`，501 模型实际返回 `Z03`。
  动作名比较须与播放器一样忽略 ASCII 大小写，否则特技会在 ATK 事件前误判
  中断；真正切到别的动作仍应结束等待。特技、法术共用同一比较逻辑。
  合约测试用原版 501 动画推进至 ATK，覆盖 1、2、3 只全存活和 3 只仅剩
  1 只的情况。死亡成员仍在原始队列中，但不应占用召唤名额。
  PC VK 隐藏运行复测：M09/1、进度 60600、种子 6，双冰蛤遭遇，队员防御等待
  AI 自行选招。开启 `PAL4_TRACE_COMBAT_STUNT=1`，修前显示 5842 但无命中；
  修后依次出现 `skill=17022`、`combat summon monster=2709 staged=1`，
  场上敌人数由 2 增至 3，503 模型后续实际行动。此项不以战斗胜负为判据。
  具体使用 `m09-01-03`，并以 `m09-01-01`、`m09-02-05` 为反例：
  后两组开场有 3 只冰蛤，仍可出现 17022，但存活数超过门槛时不应召出蟾王。
  另测 `m09-02-03`：多于一只时普攻，仅剩一只时防御。相同存档和种子下，
  最后一只冰蛤旧逻辑连续三次 5842 未命中；修后首次即召出 3200 精的蟾王，
  蟾王进入时间轴并选择了攻击目标。
  野外反馈坐标只能辅助选择复测怪群，不能据此推断玩家当时的战场存活数。

## Elemental and status immunity bindings

Skill 7034 (prescription 8083) and Skill 7674 both assign event 64,
`EASB_SEAL_IMMUNITY`. The event number is **not** a property offset. Its
script binding selects status channel 2 (after NONE and BONDAGE), i.e.
actor +508 + 2×4, word 44 relative to the +340 live property prefix.
Skill 7677 assigns event 67, `EASB_MAD_IMMUNITY`, through channel 5
(current word 47). Skills 7685–7687 reference both elemental and status immunity records.

| Group | Getter / setter thunks | Actor virtual byte offsets | Player / Monster setters | Current float words |
| --- | --- | --- | --- | --- |
| EASA | 588E60 / 588CE0 | 216 / 228 | 56D710 / 56CB90 | 36–41 |
| EASB | 588E10 / 588CA0 | 212 / 224 | 56D7E0 / 56CC50 | 42–48 |

Addresses above are hexadecimal, verified against the IDB-matched PAL4.exe
(SHA-256 `9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`).
The live setters commit before dispatching the actor-specific change event;
assigning the same value again emits nothing. Run
`pal4_combat_skill_execution_contract <gamedata>` with the original packages
to exercise 7668–7678 and 7034 on both actors, checking the full current
image and the previous float in each notification. The M15 and M19 reports
identify the binding but not the originating skill. These tests replay the
binding with matching original records, not the entire encounters.

## M01 chain

Original Skill 17006 is permanent (`EXIST_TIME=0xffffffff`, `MUTEX_ID=39`).
Its trigger-1 scalar callback now uses the shared float-584 setter against the
live actor and dispatches the corresponding float-extended change event. The
Player turn adapter accepts an unmodified permanent list with an empty timed
list. The original-data contract exercises repeated applications as well as
the initial hit. This is not a natural-playthrough or device screenshot test.

### Status replacement and icons (0.1.39 feedback #270)

On live insertion, follow 0x589170: search only the incoming skill's list
(permanent or timed). Replace a matching nonzero MUTEX_ID, or the same
skill ID for group zero. Retire old effects before adding the replacement,
and rebuild trigger-1 properties without re-entering insertion on replay.
Refreshing a timed record starts its own count at zero. Do not clear allies'
effects, the other lifetime list or unrelated groups. The five poisons use
group 39, primary ailments 40 and secondary states 41.

The HUD processes permanent then timed entries, once per actor per refresh.
It clears the ten slots and displays only the first occurrence of each valid
STATUS_ID. This is a presentation rule, not a reason to remove another skill:
7045 and 17006 both show water poison but have different lifetimes.

Item 3062 (烟月神镜) uses 7264 → 7318 plus effect 17066. The C1 property
at 0x846290 captures the source on received physical and stunt notifications
(slots 36/44, 0x56DAB0), not magic. A negative HP change routes that delta
to the source and preserves the recipient's HP (slot 168, 0x56DAC0).
Use registry IDs, not event-local synthetic addresses. The contract exercises
the original item skill, three-turn expiry, reflection, and replacement by C2.

The original Monster 2501 / Stunt 15001 path uses Skill 17057 (`FUNCTION=9136`).
It reads event 58 (`EASA_WATER_IMMUNITY`) from the actual target model. The
non-equal branch triggers Skill 17011 through the shared skill event flow. That
record uses callback 9118 to build event 2 (`CA_HP`) in mode 4, scale the target
maximum HP by `-0.15`, and apply the result through the live current-HP setter.
Its attached Skill 17001 uses callback 9000 and the shared RNG to select Skill
17006. Actor virtual 268 behavior is shared `ActorManagerSkillAction`: it
captures the real model property arrays, runs Skill 17006 callback 9105 against
the copied action state, and retains the selected skill context in the Player or
Monster model owner. Stunt rage consumption remains in the Stunt action layer.

Shared callers that already resolved a Skill record use
`CombatSkillSystemOwner::ProcessSkillRecord`. `SkillSystemDispatch` reads the
record's `FUNCTION` callback key at offset 16; that value (for example 9118) is
not a Skill database ID. Top-level requests continue to use
`ProcessSkillById`, which resolves the ID before entering the same shared chain.

Callback 9001 uses `CombatProbabilityOutcomeExtended` and reads the event value
from the registered actor state. Event read/write operations pass the original
1000/2000 schema tokens through `CombatPropertyChainOwner`; `CA_HP` writes use
the model's live HP setter. Slots 316/320 forward through the actor's actual
base/status property chain. Snapshot actor hooks 288/292 and target hooks
316/320 are empty only for the temporary `ActorSkillActionSnapshot` images,
matching the native snapshot adapter; unrecognized callbacks or property writes
remain errors.

`ReadEventPayload` resolves the logical token supplied to a synchronous
`NativeScriptEventRouter` callback. The token expires when that dispatch returns.
The adapter does not expose host pointers through the router.
Call `CleanupActorSkills` before retiring actors or destroying this adapter;
it uses the model-owned cleanup sequence, emits removal callbacks synchronously,
and releases leases held by selected action contexts.

`ProcessActorSkillBatch(actor, trigger, target)` supplies the actual actor's
permanent and timed skill collections to the shared 589780 algorithm. It
preserves permanent-before-timed order, checks the Skill record's `TRIGER`,
and dispatches the original 280/308 and 284/312 notifications around the
existing SkillSystem chain. Entries are read from the owned collections, not a
copied snapshot. Matching source contexts must resolve to live registered
actors; persistent Scene contexts without a Combat owner are rejected.
Mutation of the source collection during a batch is detected and rejected;
original behavior in that case is not yet established. The original-data
contract has been extended with controlled records for order, source context,
and rejection. The updated `pal4_combat_skill_execution_contract` passed
against original game data, including the shared RNG and the batch checks.

## Scope

Only the evidenced M01 callback path is enabled. Unsupported callback families,
extended property mutations, and skill context variants without a model owner
throw. The shared random generator is consumed in callback order and the adapter
reports only draws made through its own execution path. Native timing, action
animation, effects, and full battle equivalence are outside this adapter.

The original-data contract passes for Monster 2501 / Player 1001 using a
prepared PlayerRoster source. It exercises 17057 -> 17011 -> 17001 -> 17006,
the live `CA_HP` write, shared RNG, event payload order, and owned-context
cleanup. Its oracle checks each callback's original `FUNCTION` value. Temporary
snapshot Group4 writes map the 82 condition words present in the 167-word
`GameManagerPropertyState`; actor-only condition words 82 and 83 remain intact.
This validates the SkillSystem slice after a Stunt has dispatched it; it does
not validate Stunt motion, effects, cost, or complete combat.
# Dynamic actor lifetime

The SkillSystem must already be constructed, but `CombatSkillExecution` may
start with an empty registry. It adopts actors already present at construction;
later actors must call `RegisterActor` once after their live stats are bound.
`RetireActor` cleans that actor's skills, releases its property owner, and
rejects retirement while another actor's skill retains it as a context. For
cross-referenced skills, clean the participating actors' skills before retiring
them. Registry removal follows successful retirement. Unknown or unregistered
actor addresses are rejected and do not create property owners lazily.

The original-data contract now includes empty startup, two registrations,
incoming-context rejection, cleanup, retirement, and re-registration with a
new registry identity. The original-data Host contract passed with this
extension; it does not establish a complete Combat session.
