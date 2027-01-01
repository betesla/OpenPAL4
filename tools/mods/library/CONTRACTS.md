# P11：从原版规则出发

扩展包仍使用 `format:1`、`hostApi:"^1.0.0"` 和相应的 `requires.capabilities`。不依赖作品名、不按平台分包。计划通过之后才切换活动配置；没有挂载时不改变原版时钟或数据库。原版的存档和已启用玩法的私有分支是两类不同的目标。

## 给原版战斗换一个数值

例如，只让 M01 某个敌人的最大精变为 50，可以注册 `rules/database/my.example/000` 指向：

```json
{"schema":1,"edits":[{"table":"Monster","id":2501,"set":{"CA_MAX_HP":50}}]}
```

要求 `vk.rules.database@1`。指令、技能、AI、结算仍由游戏负责。只改同一行不同字段可组合，同一字段写入冲突不会用最后安装者静默覆盖。计划和运行时都检查数据。原字段、类型和现有键区间见 SDK 的 `reference/database_schema.inc`。不要用无效 ID 表示删除。

大规模玩法使用 `schema:2` 并同时声明 `vk.rules.database@2` 和 `vk.save.branch@1`。增加的表见 `reference/database_schema_v2.inc`。每个文件 ≤ 256 KiB；总计 ≤ 6 MiB、24,576 项，其中旧版仍限 2 MiB、4,096 项。按有序资源键拆分，每份都带 schema 和非空 edits。修改居于原版的键用 `set`；新增记录提供未占用的 `id`、原版 `clone`、局部 `name` 与 `set`。`clone` 从未修改模板复制，避免文件加载顺序改变初始值。固定表只可修改。修改原文本可使用 `{"append":"…"}` 扩展原值。

有些表的顺序本身就是规则。AiConfig、AiProperty、Stunt、Skill、Good 可用独立项 `{"table":"…","layout":[…]}` 明确最终有效 ID 和顺序，每表至多一份，不能吞掉其他编辑。DropProperty 用物品列表而不是伪造行键。不要同时替换整库和增量修改该库。数据库生效不等于每个字段都已被游戏逻辑使用；改变结算还需实际打完战斗、核对物品和经验、读回存档。

## 分支和正常进度

一般剧情、装备覆写、私有角色优先使用随档携带的分层接口。只有整套玩法会改变原生经济、升级或永久物品来源时才需要 `vk.save.branch@1`。启用分支时，按基础包 ID 和所有需要分支的包 ID、验签身份排序生成分支键，使用独立的 `.pal4-profiles/<键>/save`。首次从原档复制；以后只补首次选用且尚不存在的槽，不覆盖分支存档，不反向同步。切换分支需要重新进入游戏；调整倍率等非分支包不会丢失此前的分支。原版使用原始根路径，不会被分支里的掉落或升级污染。**此类独立分支中的主线也不会自动回写原档**；不能拿它替代可拔插覆写层的正常主线进度验收。

## 独立时钟

- `vk.presentation.pacing@1`：`presentation/dialogue-clock` 读取逐行 `format=1`、`textPercent=400`，只改变对白打字速率。`presentation/story-clock` 读取 `format=1`、`key=Escape`、`holdMs=350`、`steps=4`、`advanceMs=100`、`panel=on`，分离短按和长按。两个资源可以由不同作者提供。
- `vk.combat.rate@1`：`combat/rate/<名称>` 引用 JSON；倍率单位为千分之一，作用于战斗模拟而不是整机、媒体播放或存档时间。以下是四档示例：

```json
{"format":1,"domain":"combat","title":"战斗倍速",
 "levels":[{"value":"1x","permille":1000},{"value":"1.5x","permille":1500},
           {"value":"2x","permille":2000},{"value":"3x","permille":3000}],
 "default":"1x","next":["F8","Pad.RB"],"previous":["Pad.LB"],
 "panel":true,"hintMs":2000,
 "settings":{"level":"default_speed","hints":"show_hint","gamepad":"enable_gamepad"}}
```

这里的 settings 指向包清单中的字符串/布尔设置名。设置与运行时临时切换均不改主存档。运行前用同版本 host 的 `capabilities` 核对支持的版本，不能从其他平台曾经能运行推断当前设备已支持。

## 编队与对白操作

- 保留原生 `combat/formation` 方案的同一个提供者可再声明 `combat/formation-control` 和 `vk.combat.lineup@1`。资源指定 `format:1`、title、keyboard、gamepad、setting、fieldButton，以及两个 `modes`。setting 是自己的布尔设置。每个模式用 limit 选择 1–4 个**已入队**成员，可选 positions 为各席位 [x,z]。仅在足员时应用布局。不能把席位数当成虚构队员；已有召唤和临时队伍保持自己的阵型。战斗中改变模式只对下一场生效；此处的切换不等于修改 P9 的临时/访客队员上限。
- `vk.presentation.advance@1`：发布单实现结构化接口 `pal4.rules.dialogue@1` 的 `advancePage`。输入 page、length、finished、last、voiced、speaking、elapsedMs，均为数字，布尔状态用 0/1。返回 `{"confirm":0}` 或 `{"confirm":1}`。阶段从打字切到阅读时计时重置。宿主复查当前页，每个阶段最多触发一次常规确认；教程、选项、菜单、失焦和玩家主动操作优先。`ui/panels/playback/` 下非模态且不绑定场景的控件才可在对白中显示。
- 如果附加包必须与任意一种特定玩法组合，可让兼容版本提供同一个无方法的接口，附加包通过 `requires.interfaces` 要求其版本。没有兼容提供者时管理器在切换前报 `provider.missing`。兼容名单在作品构建侧声明，引擎不识别作品 ID。

## 跨版本读档、动作反馈与资源

- `vk.save.routing@1`：独立路由包通过 `save/routing` 声明 `{"schema":1,"seed":"empty"}`，新分支从空槽开始，已有分支不清空。无分支写入者时继续使用原版槽位。不能与另一位路由作者并用，也不能借此指定路径或写入进度。切换路由需要重启。
- 对从原版槽复制的私有玩法分支，只有有来源依据的 Property.TYPE 变更才迁移对应背包记录的分类，保留序号、数量、最近列表及收藏；目标栏已有收藏优先。未知 ID、序号冲突和不匹配的旧分类仍拒绝，不跳过坏记录，不改写源 DAT。
- `vk.ui.feedback@1`：面板控件的 `bindings` 支持 `press:<键>` 在首个按下沿触发。面板 `osd` 按动作名声明样式，按真实调用回执显示 0–maximum 的整数，支持 segments、marker、empty、unit、durationMs、fadeMs。预检拒绝同键冲突。此通知不写存档。
- 新增特效与镜头成员直接使用 `vfs/` 或 `stream/` 的包内相对名。仅当挂载表未命中才回退 CPK；已选中但损坏的块不得回退。文档、纹理及播放池按发布代隔离，活动播放对象持有原代，新请求读取新代。

## 原生战斗策略、显示和交互

- `vk.combat.policy@1` 读取 `rules/combat-policy/<名字>`。`schema:1` 的 `parents` 指定可用的父玩法与版本，一个配置只能命中一个父玩法，须有隔离分支。按需声明奖励池抽样、预测清理范围与技能记录前缀、事件快照、防御与伤害处理，不用修改战斗流程或插入包名分支。最多 16 个文档。重复设置同一策略、前缀重叠或没有合格的父玩法时拒绝激活。
- `vk.combat.hud@1` 的 `combat/hud/monsters` 与 `combat/hud/party` 描述投影目标。使用 `overhead`、`tooltip` 布尔值或同包设置名，按需开启 `statuses`；`rows` 选择 hp、rage、mp 等字段及颜色。显示随实际相机、角色与 UI 层同步，不能借此向战斗写入数值。
- `vk.interaction@1` 的 `interaction/save-point`、`interaction/leader`、`interaction/combat` 分别配置休息顺序、允许切换的区域和条件、战斗操作的可用时机与二次确认。界面与触摸调用同一原生命令，按键冲突应改绑而不是静默覆盖。
- `vk.presentation.controls@1` 在 `presentation/controls/<名字>` 定义动作和按键。可见性与暂停按来源组合；撤销一项不得撤销别的包。截图额外声明 `vk.presentation.capture@1`，输出由宿主选择。`vk.presentation.focus@1` 的 `presentation/focus` 和 `presentation/audio-focus` 分开配置窗口失焦与临时静音，不能绕过系统挂起。

## 扩展资源与渲染

- `vk.story.module@1` 配合 `vk.resource.overlay@1` 和 `vk.save.branch@1`：用 `vfs/script-source/<小写模块名>.as` 发布冷启动源码。最多 64 个内联模块，每份不超过 768 KiB，合计不超过 6 MiB。与同一模块 CSB 或节点编辑冲突。新会话从当前挂载代读取，既有执行栈不得在挂起中途换代码。这里是游戏原生剧情模块，不替代通用 TypeScript 与 Wasm 扩展。
- 多表独占玩法需要更大预算时同时声明 `vk.rules.database@2`、`vk.rules.bulk@1`、`vk.save.branch@1` 和数据文档 `bulk:true`。放宽仅限独占玩法，普通数据库包仍受原预算限制。
- 独立服装没有附带阴影时，`originalActorShadow` 按模型号提供原版主模型及阴影 DFF 的 SHA-256。加载器直接检查原始归档成员和骨架。衣柜仅接收玩家明确授权的签名包、模型和资源键，预览、保存、恢复分开。
- `vk.render.sun@1` 的独立光照描述见 [实时方向光、反射与间接光](../render/sun.md)。设备不支持硬件射线时使用光栅降级。普通材质包不必开启光追。

### 仙灵学习策略（官方包 1.7.0）

单一结构化服务 `pal4.rules.study@1`，与战斗施法报价 `pal4.rules.magic` 无关。完整接口直接取 SDK 内 pal4.base/mod.json 的 provides 条目和 src/study.ts；类型见 gameplay.d.ts 的 StudyPolicy。第三方可提供同名服务并在 profile.providers 选择，或用 `@service/pal4.rules.study::studyAdmission(json)->json` 的 replace 挂钩（指纹按输入/输出 schema），两种方式都要求 `requires.capabilities` 包含 `vk.save.branch@1`，冷启动切换，勿与原版主档混写。

* `studyAllowance({role,level}) → {value}`：role 是传给原始资格查询的 ROLE_ID 有符号字，**不是队伍序号**。官方为 level + (role===2 ? 9 : 4)，保留有符号 32 位加法语义。扩展返回 0…2147483647 的整数；超界、异常、无服务采用原生查询。
* `studyAdmission({role,level,magic,element,cost,minimum,paid,available,invested,remaining}) → {allowed}`：返回 0 或 1。magic 为技能 ID，element 取 0 到 4，cost 和 minimum 来自 Magic 价格与累计要求，paid 为该招记录，available 是当前资格，invested 为本系实付，remaining 是扣掉全部消费后的余额。官方需要余额和本系投入均足够；第三方可改变学习门槛（例如允许提前跨阶），不能跳过余额检查、改写价格或重新扣已学技能。展示与提交分别调用，按纯函数编写，提交时资格只询价一次。已学施放沿原路径。
* 资格是计算值，不覆盖任何已学记录。降低额度时旧账可导致负余额，不新增学习也不强制洗点。`ledgerOnly` 重置继续逐项核对价格、系别、招式及基础/实际属性；总额最多为原资格和当前资格较大者，只按账本原扣点撤销。超出二者的旧高额消费需恢复原提供者，不能猜测补点。使用扩展保存时的分支由作者签名和写入者集合标识；停用后返回原进度，不把分支覆盖主档。

## 战斗导演：开场有效属性

`battle/director` 的配置可独立声明 `"affinity": true`。开启后读取 `state.roster[i].affinity`，并向怪物的 `level` 提供其生效记录中的等级。未声明时保持原有帧结构、预算和怪物等级缺省值；无须为了只读属性开启库存、扣费等 `loadout` 功能。玩家与怪物使用同一条路径，快照来自本场实例当前属性，包含已生效的表改动和装备，而非脚本按怪物 ID 猜测。不是每帧订阅，后续导演私有状态由脚本管理，不会因此写回主档。

| 字段 | 顺序和单位 |
| --- | --- |
| `elements` | 水、火、雷、风、土，5 个有符号整数 |
| `additional` | 物理、水、火、雷、风、土，6 个有符号整数，保留原生单位 |
| `react`、`extract` | 同上 6 通道，浮点反伤和吸收系数，保留 0 和大于 1 的数值，不转百分数 |
| `damage` | 法术、物理伤害乘数，浮点 |

见 [TypeScript 类型](../ports/p10/gameplay.d.ts) 和 [读取实现](../../../game/core/mods/director_affinity.h)。使用该选项或 `loadout` 时，开场状态连同已有私有记录和目录总计最多 47,000 个 UTF-8 字节，后续单帧状态最多 49,152 字节。含有非有限数值或超出预算的请求不能成为有效开场；不得通过丢弃部分队员来规避上限。

## 战利品件数与经验领取资格（官方 1.8.0）

`pal4.rules.award@1` 是独立结构化服务；替换方与服务 Hook 均须声明 `vk.save.branch@1`。原 `pal4.rules.settlement@1` 接口、签名和抽选顺序不变。可复制 SDK 的 `combat/demo.award` 工程：它对已抽中的奖品给两份，且本场普通经验均不领取；不新增物品种类、不强制命中、不追溯改变已有经验，不需要原生程序。卸下回到原分支，**不是**将挑战进度写回原槽。

* `awardCount({origin,item,roll,slot,state,pool}) → {count}`：怪物已命中的槽为 origin=0，slot 0..3，state 为原生结算状态 3/4，pool=0；评价奖品从数据库池实际选中后 origin=1，slot=-1，state=0，pool 为类别 1..6。item 为候选 ID，roll 为本次原抽样余数 0..999。官方一份。同种物品逐次计算再按原树合并。只接受 0..99 的整数，0 不插入本次奖励；背包上限和收集品仍走原发放流程。脚本单独授予或已在树内的物品不追溯翻倍。
* `awardEligibility({slot,level,amount,ready,inactive,focus,defeated}) → {allowed}`：原生四槽 0..3，amount 是评价处理后的报告经验（有符号），四个标志均为数字 0/1，defeated 指原生角色状态三。官方倒地不领，其余可领。等级 ≥99 或非原生四槽不询问，不能绕过封顶。拒绝时原报告写零并继续正常经验/升级维护；允许时原样经过 `settleExperience`，不负责复活。扩展角色自己的成长、独立战斗世界及支线单独奖励不属于此接口。
* 对每次判断独立校验。缺包、错误、非有限、非整数、越界回到对应原生判定。保留原抽样次数、读表顺序、整数累加和浮点截断；未声明新接口的旧基础包继续走本机实现。SDK 类型见 gameplay.d.ts，官方同源实现见 pal4.base/src/award.ts。

### 多个界面占用同一区域

不同作者包的 `ui/panels/` 常驻非模态面板可以整组平移。解析按固定面板优先、按钮较多优先、资源键稳定顺序处理；先保留不冲突的面板，再在 800×600 逻辑坐标内挑选最近的可用偏移。优先留 4 像素间距，放不下可紧贴，不改变控件尺寸、面板内部距离、绑定或焦点顺序。命中和绘制均使用布局后的实际矩形；开发工具应读回矩形，不能把作者的初始坐标当作最终点击位置。

同包声明互相压住、重复快捷键、侵入系统开关、固定面板之间交叠及无安全位置时仍拒绝激活。场景和模态界面不会被自动挪走。此规则只解决占位冲突，不会替玩家选定两个包中哪个提供排他逻辑。

### 原生战斗死亡决策 · pal4.base 1.9.0

`pal4.rules.death@1` 是可替换的结构化服务；实现方和 Hook 都必须声明 `vk.save.branch@1`，见 SDK 的 `combat/demo.death` 与 `ports/p10/gameplay.d.ts`。示例在有复活标志的原生战斗中让敌方按普通死亡处理、我方以半血复生；无复活标志不凭空续命。停用回到原分支，不合并挑战进度。旧版基础包没有此服务，走原生路径。

* 仅当原生事件属性 EAST_E 请求死亡时，调用 `deathDecision({requested,reviveState,healthState,player})`。输入是请求值 3、当前 EAST_F 属性、写入前原生生命状态、玩家/怪物标志 1/0，均为整数，不传地址。不拦截绕过此事件的原始写入或独立战斗框架。
* 普通死亡必须返回 `{revive:0,hpBasis:0,consumeSkill:0}`，继续原属性分派，不由本规则消耗标志。仅正的 EAST_F 可返回 `{revive:1,hpBasis:1..10000,consumeSkill:0..2147483647}`，均为整数。非零技能必须在当前战斗技能表中可查，只清除此角色名下的对应有效技能；原生列表处理在未命中时也会重算属性。0 表示不调用此次技能清除。
* 官方规则仅 EAST_F 为 1 时复生，满血，消耗 7432。一次校验整份决定；缺失、异常、非法组合或未登记技能整体回退原版，不先落部分效果。复生依次清 EAST_F、读取清除后的最大 HP、按万分比向下取整（正上限最少 1）、写当前 HP、发 ae_revive、按选择清技能、读回生命状态。回调失败向上报错，不重放已通知事件；并非能撤销原生观察者的事务。无新增随机抽样或存档字段。
