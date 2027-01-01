# 官方战斗特技规则 · pal4.base 1.5.0

两个独立可覆写的结构化服务方法，接口为 pal4.rules.stunt@1.0.0，输入/输出键见 pal4.base/mod.json，官方实现见 src/stunt.ts。重编签名包而非原生代码即可换规则。非基础包提供服务或挂 @service/pal4.rules.stunt:: 任意方法必须声明 vk.save.branch@1，使用独立分支冷启动。原来受信任基础包即本世界的规则所有者。限制针对该接口；不是对所有引擎 Hook 的沙箱承诺。

- stuntAccess：已学习且未被禁用才允许。skill、property 为行内前置能力与持有道具 ID；非零分别要求未失效的定时/常驻能力和已定义的道具非空。作者可按当前记录放宽或收紧门槛，不改技能表、学习列表和道具。返回必须为三个 0/1，不能强制检查不存在的前置。战斗 UI、角色的可选技能来源、目标合法性和实际资源是否够用仍由宿主控制，并不保证把未学技能加入候选。
- stuntCharges：用气、钱、五对道具 ID/数量，按原始槽位和消耗条件生成整组有符号扣款。负值为扣，0 为不扣；有效范围 -2147483647…0 整数。不能创收、改目标/物品 ID、使用空槽或改变重复 ID 槽的数量。原有重复 ID 按原顺序逐槽判断并逐槽派发，不合并。空槽中遗留的数量字段保持原样。原始负数哨兵或不完整行沿用原路径。报价和准入分别整组验证、失败各回退原生。服务也可能在候选遍历期间多次执行，作者应提供纯函数，不能依据调用次数定价。
- battle_flow 绑定 Stunt 命令、重复与 CombatStuntActions::CanPlayerUse；玩家 AI 在 CombatAiActions 重用同一规则，保留其对未登记物品的不同处理。创建动作时重新验证，若改价只复制本次行，原数据不写。任务镜像、普通 CombatStuntActionChild 和快速 CombatQuickStuntChild 共享已审核报价；真正扣款由既有 StuntTask 在原始时点执行，不在命中或多目标时再次询价。未提供该接口时按原价原规则。从 1.6.0 起，战斗选择列表直接消费本次报价和准入，不再二次按原始气/道具价禁用已降价技能；其他静态说明文字、怪物、探索界面和非战斗施法仍不改，也不在这里重定义目标、播放或资源库存语义。

## 测试

1. Node 24：python -B tools/mods/combat/test_stunt.py --offline。80 组 TS 公式边界，不启动宿主。
2. 原生 pal4_stunt_task_tests：原有流程不变，并使用受控分派和真实 StuntTask::SetTarget 校验扣款顺序、非法组、零槽、重复和哨兵保护。
3. python -B tools/mods/combat/test_stunt.py <pal4_mod.exe> <新官方根目录> --profiles <新建私有目录>。实际签名包走 session；验证无分支声明的 provider 和替换被拒、合法整接口 provider 和单方法替换仅气减半向下取整、停用后恢复。官方目录须已有 library/pal4.base.p4mod 和 trust.json。自动生成 stock、replacement 两套 profile 仅供隔离试玩。
4. PC 和 Android 用同一份已学特技且气足够的私有进度做双跑，分别选择同一已学、可对同一目标施放、原费用明确且非零的特技。对照原版无包与 stock，在扣款瞬间比对气、钱和各道具、目标、动作次数；replacement 的气扣应变为 floor(原气耗/2)，钱和材料不变。另验证气不足/恰好充足、禁用、缺依赖、缺道具、玩家自动战斗与重复。货币和气可能受其他动作修正，不能仅比战后余额。检查规则调用计数 accepted 与 fallback，不以存在已挂载包代替实际使用。两份私有配置不要共用生产档。
