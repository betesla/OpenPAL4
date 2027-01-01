# 战斗主动仙术规则 · pal4.base 1.6.0

官方公式见 `pal4.base/src/magic.ts`，结构及入口登记在 `pal4.base/mod.json`。接口 `pal4.rules.magic@1.0.0` 只有一个方法 `magicQuote`，避免分别放行和定价得出两套结果。可以提供整套接口或 Hook `@service/pal4.rules.magic::magicQuote(json)->json`；非基包两种方式都要声明 `vk.save.branch@1` 并在私有分支冷启。不是给任意原生 Hook 添加沙箱。未提供服务的签名旧基础包仍可运行，无须改其清单。

| 数值字段 | 约定 |
| --- | --- |
| role、magic、element | 出手角色 ID、原表键、表内五灵索引。不是地址或当前队列序号。 |
| learned、forbidden | 当前角色在该系的学习状态与禁用标志，0 或 1。 |
| repeat | 正常选择和玩家 AI 为 0；原生上一动作的重复转换为 1。后者原本仅再查神与命令可用性，不再按学习表或封禁表筛一次。 |
| mp、cost | 当前神、原始 CONSUMED_MP，绝不把上次折后价再送去打折。 |
| → allowed、mpDelta | 0/1 整数开关；有符号扣神，-2147483647…0 整数，0 免费。引擎仍检查当前神是否足够。不得借机补神；报价整组错误回退原准入和消耗。 |

例如将原价减半取整，且仅在正常学习状态或合法重复时允许：

```ts
function alternate(x:any) {
    const cost = Math.trunc(x.cost/2);
    const access = x.repeat !== 0 || (x.learned !== 0 && x.forbidden === 0);
    return {allowed: access && x.mp >= cost ? 1 : 0, mpDelta: -cost};
}
```

## 何时问价与付款

- 准入与价格必须为纯函数。Rml 进入/切换类别时，每个有效行取一次组合报价，不在绘制/悬停时付费，也不为同一行再调一套准入。特技的展示同用 `stuntCharges`、`stuntAccess` 和实际材料、技能、金钱及气的校验，不再拿未打折的旧价压住新准入。无服务仍按旧 UI 处理。
- 预览不锁定法术、目标或存量。命令选择、玩家 AI 候选和实际创建动作均以当时状态验证，不能靠调用次数或服务自身的副作用定价。重复在原生转换时重新按原表问一次；若通过且目标及命令合法，直接消费该报价创建本次动作，若拒绝则保留原来的普通攻击回退。重复回调只在该转换内部同步使用，不可跨帧持有。签名脚本自行写别的服务或内部全局变量，不是宿主可自动撤销的 UI 行为。
- 结算从未转到 UI 或脚本。仅改价时拷贝一行，在父任务保有到结束；同一行产生逻辑记录、普通与快速子动作。正常 `MagicActionTask` 与快速 `CastMagicTask` 仍在原 `SetTarget` 调扣神，群体、多命中不额外收费。未修改共享记录、技能身份、目标有效性、出手时序或施法特效。原始负哨兵、异常/缺失数据走原路径，不臆断其价格。
- 本接口只针对战斗中玩家主动 Magic；怪物（含脚本敌人）、探索菜单施法、技能附带伤害、道具和特技定价不从这里经过。不会把未学技能自动加入玩家候选或解除通用命令限制。

## 验收

1. Node 24：`python -B tools/mods/combat/test_magic.py --offline`，同时复跑 `test_stunt.py --offline`。只验证 TS 公式，非实战。
2. 原生目标 `pal4_combat_cast_magic_effect_contract`、`pal4_combat_command_selection_contract`、`pal4_stunt_task_tests`。分别检查正常/快速群体实扣一次与坏报价回退、预览及解绑、不回退特技扣款检查。原生向量用受控分派，不冒充签名服务。
3. 重建宿主和 1.6.0 基础包后：`python -B tools/mods/combat/test_magic.py <pal4_mod.exe> <官方已签根目录> --profiles <不存在的私有目录>`。使用临时签名提供者及单方法 Hook；未声明私有分支的两种替换均须拒绝，合法改价时须有私有分支，停用复原。与 `test_stunt.py` 使用不同输出目录。
4. 用上述 stock/replacement 私有配置、同一份独立战前进度在 PC 与 Android 各跑。若角色已学原消耗 15 的法术，原版/stock 显示 15，replacement 显示 7；神 7 前者灰、后者可选，神 6 均灰。打开、切页、悬停、取消目标后神/钱/物品保持原值；手动正常施放与快速群攻按起手仅扣一次。神仍足够时重复应继续扣 7 而非 3，不够时检查原生回退。另核对玩家托管、敌方魔法原价、禁用、旧签基包及特技同类半价。比对付款前后即时神/气，不能只看战后状态或仅看接口调用计数。
