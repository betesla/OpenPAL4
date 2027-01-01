# 自定义角色与动态队伍（party / schema 1）

队伍是当前游戏线程独立维护的扩展名单。每个角色由 `包 ID:角色 ID` 标识，既不是玩家四槽索引，也不是模型号。不同角色可以使用同一模型，不同包也可以声明同名角色。队伍模块不写原版 PlayerRoster、装备库或主存档。默认角色状态只存在于这次运行中；指定 `"persist":1` 后，角色进度、队列与交易记录进入该包的私有存档层。详见[持久队伍、动态商店与实机验收](ports/p9/party/README.md)。原版队友的正常战斗结算由战斗系统处理。

## 从签名包声明

在普通 `mod.json` 的 `resources` 增加 `"party/demo.party": "content/party.json"`。沿用 [小包构建、签名、验签流程](README.md)。宿主只读取 lock 中胜出的已验文件；若希望多个包共同加入不要争同一个键。按完整资源键的字典顺序先注册所有角色，再依次添加 `members`，顺序即上场顺序。以下示例假设包 ID 为 `demo.party`：

```json
{
  "schema": 1,
  "characters": [
    {
      "id": "guest", "name": "访客", "model": "107",
      "hp": 140, "mp": 25, "attack": 18, "defense": 8, "speed": 12,
      "skills": ["heal"], "equipment": {"hand":"sword"}
    },
    {
      "id": "guide", "name": "引路人", "model": "103",
      "hp": 120, "maxHp": 180, "attack": 20, "defense": 9, "speed": 13
    }
  ],
  "gear": {
    "sword": {"attack":6, "defense":-2, "speed":3, "skills":["ice"]}
  },
  "members": ["guest"]
}
```

此时 `demo.party:guest` 在队，实际攻、防、速分别为 24、6、15，可用技能 ID 为 `heal` 和 `ice`。`guide` 已注册但不在队。引用当前包角色可省略包名；跨包引用须写全名，并在清单中声明所需包依赖。装备 ID 默认相对**角色所属包**；借用其他包的装备写 `other.pack:sword`。没有对应 gear 定义的装备仍保留标识，供其他系统查询，但不自动赋予属性。每个槽累计一次装备加成，再把攻、防限制在 0–1,000,000、速度限制在 1–1,000,000。装备技能与已学技能去重，卸下装备不会丢失已学技能。配装不会替换模型或自动扣原版背包物品。

角色 ID 为不含冒号的 ASCII 标识（至多 96 字符）。`maxHp` 默认 `hp`、`mp` 默认 0、`maxMp` 默认 `mp`；各数值为整数，生命上限至少 1，生命和法力不得超上限。最多 128 份文档、每份 1 MiB、总计 4 MiB；最多注册 1,024 个角色、4,096 种装备、256 条事件绑定。每个角色最多 256 个已学技能、64 个自定义装备槽，每件装备最多附加 16 个技能。未知字段、重复身份、未定义成员、重复入队均拒绝。

## 由 TypeScript / Wasm 决定何时变更

在同包清单声明 `"provides":{"party.actions":{"version":"1.0.0","multi":true,"methods":["recruit"]}}`，以及 `"entry":"src/main.ts"`。例如：

```ts
function init(): number { return 0; }
function recruit(partySize: number): number { return partySize < 6 ? 1 : 0; }
```

也可用 `wasmSource` 和 C 函数 `int recruit(int partySize) { return partySize < 6; }`，入口遵循 [guest 约定](guest.md)。在上例的 `content/party.json` 顶层增加以下字段：

```json
"actions": [
  {
    "event":"load", "handler":"recruit", "result":1,
    "commands":[
      {"op":"join", "id":"guide"},
      {"op":"move", "id":"guide", "position":0},
      {"op":"learn", "id":"guide", "skill":"ice"},
      {"op":"equip", "id":"guide", "slot":"hand", "item":"sword"}
    ]
  }
]
```

每个事件只调用一次每个同包方法，比较其 i32 返回值；匹配才执行，不匹配不改变队伍。相同的所有者、事件、方法、返回值组合只能绑定一条命令组。非 UI 事件由 `service.call` 调用同包 `party.actions`；UI 直接消费同包 `ui.actions` 的成功回执，不会再次调用脚本。仅配置多个包时不会串用同名方法。

| event | 触发点与方法输入 |
|---|---|
| load | 有效队伍文档变化并激活后；输入为声明的在队人数。预览阶段不执行脚本。 |
| battle | 接管框架读取名单前；输入为敌人数。 |
| victory | 胜利将扩展角色 HP/MP 写入队伍后；输入为敌人数。 |
| scene | 启动扩展场景时间轴前；输入为场景装载代次的低 31 位，不是地图编号。 |
| ui | 已验证面板的同包动作成功后；使用其原始返回值选命令，随后才分发场景动作。 |

每组 1–128 条命令。除示例外还可 `{"op":"leave","id":"guide"}`（离队但保留定义）、`{"op":"update","id":"guest","hp":80,"mp":10}`（同时修改当前 HP/MP）。`move.position` 是从 0 起的在队位置；`equip.item` 为空字符串表示卸下。命令顺序生效，一个事件的队伍修改整体提交，非法成员或越界则整批拒绝；不会回滚脚本自己已经执行的其他行为。准备后续事件时要考虑重复进入，避免对在队角色再次执行 join。

## 实际消费边界

P9 的原生访客由 `combat/formation.guests` 显式选择已在队的完整角色 ID；这是不同于下文 `battle/framework` 的另一条接入路径。出场上限、战斗可用技能以实际战斗宿主为准，单独安装角色定义仍不会改变原生阵型。持久化模块不增加原版第四槽之后的 DAT 字段。

- **场景**：[章节时间轴](../../game/app/mods/chapter_timeline.cpp) 的演员可以指定 `"party":"demo.party:guest"`，与 `model`、`object` 三选一。必须已经在队。这里读取的是 `PALActor` 目录的模型**基名**（例如 `107`），要求模型、贴图、动作等实际资源可由该章节的资源加载器读取；声明一个 ID 并不生成模型。通用角色表允许可移植逻辑路径，不能把含斜杠的路径直接交给此基名接口。时间轴的包名及角色名各限 64 字符。当前不会自动生成常驻大地图跟随者。
- **探索领队**：同一签名包提供 `party/*` 的 `persist:1` 与 `control/leader`（`{"schema":1}`）。按该包队列顺序选首名存活队员，调序、离队和重读都会更新。自由探索时用该角色自己的同名动作及骨架跟随实际控制体，原脚本角色、碰撞和存档身份不变；缺少对应动作、剧情接管或跳跃时回退。只支持原游戏可读取的模型基名，不生成常驻队友或新剧情身份。
- **原生阵型**：选择 `combat/formation`，在 `guests` 明确列出要上场的 `包ID:角色ID`。原生 1–6 座，至少预留一个基础位；角色须在队才出场。原生攻击/防御/速度等从私有投影读取，胜利时精、神按修订号结算。原版临时挑战与正常成长场次的区别及示例见 [P9](ports/P9.md)。
- **战斗**：[battle/framework 接管](../../game/app/mods/battle_session.cpp) 将扩展角色追加到原版在场角色与敌人之间；不是向原始四个 PlayerSlot 填入新 ID。当前 [框架](../../game/core/mods/battle_framework.cpp) 的双方参战单位合计上限 128，规则表最多 32 个技能。角色的技能 ID 要与框架定义一致，非空列表用作允许列表；空列表表示框架不按技能 ID 限制。只声明一个 ID 不会生成对应的技能脚本、原版招式或战斗 3D 模型。只有名单没有阵型时，原生战斗不自动扩充槽位；同时提供两者时，同一角色不会重复参加接管模拟。
- **C++**：主机 `LoadParty(lock, library)` 负责签名来源、身份、版本、摘要、所有者接口校验；游戏端在激活后 `RefreshParty()`，通过同一代次的已签内容重建。资源键、包、签名作者、文档字节完全相同的刷新保留进度；文档或作者改变重新建表，卸载清空。游戏线程的 `ActiveParty().find(fullId)` 查询含离队者的定义与当前有效属性；`scene()` / `battle()` 返回在队快照。结算只允许改变当次快照的 HP/MP，不允许更换成员、改属性或重复结算旧版本。通过 `apply` 直接提交命令时一律用全限定 ID。
- **测试**：[party_tests.cpp](../../game/tests/mods/party_tests.cpp) 覆盖七人队列、跨包装备、重载保留、未验签/过期锁拒绝、脚本回执分支、异常回滚和结算防重放。该独立测试使用内存包快照与方法回调，不能代替真实签名、解释器和游戏现场验证。
