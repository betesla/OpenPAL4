# S1.2：从已发现清单试装

入口 [resolve](../../game/core/mods/resolver.cpp) 接收通过发现层校验的清单表、玩家配置和可选的上一份锁。每个 ID 只有一个已安装版本。函数不执行脚本、不写文件、不读取系统能力或玩家档，也不修改上一份锁。返回候选锁不表示已激活。

## 配置与选择

以下是字段示意，引用的 ID、资源键及签名需在实际包里存在：

```json
{
  "base": "world",
  "enabled": ["demo.a", "demo.b", "demo.c", "demo.patch"],
  "capabilities": ["effects.flash"],
  "providers": {"combat.rules": "demo.b"},
  "resources": {"hud/icon": "demo.c"},
  "replacements": {"demo.b/physical::damage(i32)->i32": "demo.patch/replaceDamage"},
  "settings": {"demo.c": {"bonus": 20}}
}
```

- 必填 `base` 和 `enabled`。基础包恰好一个，不能重复列入扩展。只解析已选中的包，不隐式启用、下载或执行依赖。配置中的能力是宿主本次授予的集合，不从包的申请反向授权。设置按已启用包的声明补默认值，检查 int 范围及 bool/string 类型，未启用包的设置不入锁。
- [版本范围](../../game/core/mods/resolver_version.cpp) 接受无前导零的三段十进制无符号 32 位版本、精确值、`*`、`=`、`>`、`>=`、`<`、`<=`、`^`、`~`，空白分隔的各项必须同时满足。例：`>=1.1.0 <2.0.0`；`~1.2.3` 固定前两段；`^0.2.3` 不含 0.3.0，`^0.0.3` 只含 0.0.3。不支持预发行、构建后缀、缩写或 OR。接口匹配用声明的接口版本，不用提供包的发布版本。
- 先处理硬依赖，检查冲突、宿主 API 与能力。独占接口按全部硬需求取交集；有多个可用者时玩家显式选择优先，其次复用仍可用的旧锁选项，否则要求选择。全部提供者均声明 `multi:true` 时同时注册，消费者只连接各自兼容的实现，不接受单选。相同接口的独占和多实现声明不能混用。
- 缺失或不兼容的软依赖、会形成环的软边只记入 `degraded`。包顺序按硬边和可保留的软边拓扑排序，基础包就绪时优先，其他同级按稳定 ID。没有全局“后加载者覆盖”。
- 资源逐逻辑键选择。只有基础包和一个扩展时默认扩展覆盖；同键多扩展需可复用的旧选择或玩家选择。多个 Replace 只接受一个生效处理器。显式选择无效则报错，不回退旧锁。

## 接口与私有目标

S2 的 `hookOrder` 为可选的按目标、阶段手动排序。例如 `{"hookOrder":{"pal4.base/physical::physical.magnitude(f32)->f32":{"after":["demo.power/boost","demo.cap/limit"]}}}`。列表必须是该阶段全部已启用处理器的排列；目标不存在、重复、遗漏或尝试排序 Replace 均报 `hook.order`。手动次序与作者硬约束一起求解，矛盾报 `hook.cycle`。最终次序记录在锁的 `hooks`。Replace 仍由 `replacements` 唯一选择。

如 A、B 都提供 `combat.rules`，C 只依赖这个接口，D 需要 A 的私有函数：

| 选择 | 结果 |
| --- | --- |
| A、C、D | C 和 D 均可用 |
| B、C、D | D 缺 A，报 `dependency.missing` 并给出链；不激活半套候选 |
| B、C | C 重新绑定 B，无 D 的旧 Hook |
| A、B、C、D，指定 B | 若 D 同时要求该接口且 Hook A，则 `hook.provider`；若 D 仅声明具体包依赖并 Hook 普通函数，则仍可用 |

跨包 Hook 须在 `requires.packages` 声明所有者。按完整目标签名查找，声明了 `fingerprint` 时强制比较；未声明时记录本次目标指纹，不代表跨版本私有兼容保证。[Hook 排序](../../game/core/mods/resolver_hooks.h) 以目标和阶段分组，仅同组的 `before`、`after` 参与排序，缺失的排序对象不自动安装。多个 Replace 由选择表决定唯一赢家，不以排序解决互斥。阶段执行由运行时负责，不能按 JSON 对象键顺序执行。

## 锁与诊断

锁含 `format=1`、`hostApi`、`base`、`packages`（版本、内容摘要）、`order`、`providers`（数组）、`interfaceVersions`（存在提供者时）、`hooks`、`hookFingerprints`、`replacements`、`resources`、`capabilities`、`settings`、`edges`、`degraded`。边的 `from` 是消费者，`to` 是前置包；`optional` 区分软硬边。旧锁只提供选择提示，实际版本、指纹、顺序和摘要都重新计算。

错误是 `ModError.diagnostic`。选择问题看 `provider.choice`、`resource.choice`、`replacement.choice`；依赖问题看 `dependency.missing`、`dependency.version`、`provider.missing`、`capability.missing`、`package.conflict`；目标问题看 `hook.target`、`hook.fingerprint`、`hook.provider`。包或 Hook 硬环分别报 `dependency.cycle` 和 `hook.cycle`，`details.cycle` 给闭合路径。失败不修改现有配置。回归入口为 [pal4_mod_contract](../../game/tests/mods/resolver_tests.cpp)，覆盖 A/B 互换、顺序置换、选择复用、冲突与降级。
