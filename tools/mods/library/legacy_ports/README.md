# 北风 7P 五作：P8 本地移植来源映射

本目录只处理历史 P8 五作签名包及其官方基础包，不把探针、P3 实验或第三方作品称作正式移植。源目录 `tools/mods/library/sources.json` 是本机登记快照，不是本次联网核验。北风 7P 是原作作者；下表的 VK 包由本地测试密钥签名，检查的六份 manifest **均无 author 字段**，不得把原作作者或当前 RW 签名公钥当成 VK 签名身份。VK 版本是各自移植版本，不是 RW 发行版本。

|原作及当前登记|历史 VK 包 / 版本|本地验签资源|可确认的功能与范围|
|---|---|---:|---|
|色关·帐里人 `beifeng7p.dream_trial` 0.1.6|同 ID 0.2.0|118|原剧情锚点、私有场景、对白/镜头与单人遭遇、私有结算及恢复；P8 PC 记录到酒关后回财关。败逃与其他设备完整流程不能由计划推断。|
|倚栏歌榭·花间宴 `beifeng7p.dance_stage` 1.2.9|`local.feast` 1.4.0|1731|宴席交互、选曲选角、收费/打赏、舞台动作机位与音频描述；历史转换按 1.2.9 逻辑，来源资源为本地 1.2.8 分包，不能称为完整 1.2.9 素材。外置流式块不可缺。|
|山海行·御剑飞行 `beifeng7p.swordflight` **1.1.3**|同 ID 1.2.0|5|P8 记录为基于较早 1.1.0 作品的三维世界地图航程、加速/跳过与一次性交还；不是地图内自由飞行，尚未对照 1.1.3 的全部更新。|
|第一人称 `beifeng7p.first_person` 0.4.9|同 ID 0.5.0|1|角色眼位、遮挡和开关等视图配置；各剧情与设备的全覆盖未验证。|
|霁月流萤 `beifeng7p.lm107_tripo` 0.1.32|`local.lm107_compact` 0.1.32|122|106/107 及两个剧情模型、动作、贴图和阴影资源覆盖；历史 ZIP 对照 122 项，特殊剧情和全部动作没有逐项现场验收。|

P8 配套 `pal4.base` 1.1.0、5 资源，含 JS/Wasm 玩法基础，实际以输入目录 trust.json 验证。当前登记还包括作者后来的 `beifeng7p.lm107_core` 0.2.3（角色基础包）与 `beifeng7p.lm107_pearsnow` 0.2.3（独立外观）；**历史五作锁中没有这两个包**，不能推断它们已接入、与旧模型等价或是旧包依赖。登记来源的 SHA 和作者分别取自 [sources.json](../sources.json)。

## 可重复组装和审计（离线、不重签）

`assemble.py` 从已有 P8 六份本地已签归档创建独立新配置和外置块库：逐包调用真实 host inspect、对照 VK ID/版本/资源数、来源登记的作者与版本及每个文件 SHA；`plan` 求有效块索引并全量校验块长度和 SHA，复制后再次求锁。它不调用 apply，不启动 VM、游戏或 RW DLL，不运行或下载音乐。原始包及块不改动；签名身份不伪造。输出是**本地历史候选重组**，不应当作为原作者更新发布，也不是从原作者源码重新构建。

```powershell
$root='I:/PAL4/objs/mod-s4/p8/feast'
$hostExe='I:/PAL4/objs/mod-s4/vm/pal4_mod.exe'
python -B tools/mods/library/legacy_ports/assemble.py --host $hostExe --source "$root/signed" --store "$root/store" --output <全新树外目录>
# 只验签与核验外置块，输出紧凑报告，不复制资料：加 --audit-only
```

输出 `profile/{library,trust.json,profile.json,profile.lock}`、同级 `store/<sha256>` 和 `receipt.json`；块复制可能需要数 GB。缺块、签名/版本/资源数不符或登记漂移拒绝，不用历史结果冒充现有版本。报告含原始源登记和实际 VK 摘要、公钥及资源数。`plan` 仅说明静态解析，不代表 VM 激活、场景加载、视觉/音频或游戏流程已通过；本次仅逐包 inspect 和 plan 成功，未复制或全量核验块、未运行游戏。

如要**从私有源码/素材重新构建**而不是复用历史签名产物：帐里人参考 [P8 剧情转换](../../ports/p6/trial/p8.md)，宴会参考 [P8 导演构建](../../ports/p6/feast/DIRECTOR.md)，御剑与第一人称参考 [视图构建](../../ports/p6/view/providers.md)，服装参考 [资源转换及逐项对照](../../ports/p6/outfit/README.md)，最后按 [P8 流程](../../ports/P8.md) 组合和附加试玩条目。上游脚本的私钥、原始资源及试玩档均须调用者本地提供；缺资料或源版本不一致时应停止，不用探针替代。五作相关资源与既有真实验收范围、未验内容见 [P8](../../ports/P8.md) 和 [P7 复盘](../../ports/P7-gap-review.md)。
## 离线写入签名来源署名

`recredit.py` 先执行前述真实 host inspect/plan 与来源登记核对，只修改每个已验签包的 `mod.json`：添加 `author`、`name`、`origin`（当前 RW 目录身份、版本、feed、归档 SHA、公钥文本）和 `legacyPortSourceVersion`；花间宴另加 `legacyPortResourceSourceVersion=1.2.8`。例如御剑写当前登记 `origin.version=1.1.3`，同时写历史来源 `legacyPortSourceVersion=1.1.0`，保留原 VK 版本 1.2.0；不表示已实现 1.1.3。目录 sourceKey 只是原来源登记，不是 VK 包签名公钥。`pal4.base` 原封不动。五作 ID、资源、TS/Wasm、试玩、依赖、已有版本和其余清单字段不变；逐成员比较非 manifest 字节，再用 host 验新签名及 plan，并核对完整流块计划不变。不会读取、复制或下载外置音频块。

```powershell
python -B tools/mods/library/legacy_ports/recredit.py --host I:/PAL4/objs/mod-s4/vm/pal4_mod.exe --source I:/PAL4/objs/mod-s4/p8/feast/signed --key <已有私有签名密钥.pem> --output <全新树外私有目录>
# 若密钥并非历史包原签名者，先确认独立信任身份和存档隔离，再显式加 --allow-new-signer
python -B tools/mods/library/legacy_ports/test_recredit.py
```

默认必须与五份原 VK 签名均相同；更换签名者即便 ID 不变，信任关系、私有存档作者身份及故事检查点可能不兼容，不能当作无损升级。显式允许换签只生成供审查的本地候选，**不自动迁移存档或信任**。若五包原签名不同，想保留全部身份必须分别用相应私钥改造工具后重新验证；本工具拒绝悄然换签。改签后所有包摘要和锁摘要改变，即便同一密钥也可能使绑定旧 digest 的检查点挂起。输出失败时没有 receipt，保留未发布的部分候选供检查，源包与已有输出均不修改。上述测试仅检查元数据转换和异常格式；尚未实际用私钥运行或验证新包，须由主代理在私有目录执行。额外流块库沿用既有 store，不由此脚本复制或签入。
