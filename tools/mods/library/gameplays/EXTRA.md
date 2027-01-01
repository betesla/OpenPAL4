# 玩法目录补充批次（独立于 22 个数据库版本）

[extra_sources.json](extra_sources.json) 固定剩余 25 个发行条目。目录署名与签名署名分列，开发者转换后需用自己的 VK 密钥重签，不能沿用旧签名。工具不执行 DLL、不获取音乐；仅生成私有工程，不自动发布。不应把原版 CPK、作者整包、缓存、私钥放进工作树。

## 重跑

Python 3.11+、cryptography；在 [README](README.md) 的三库基线外，需要用户自有的 Effect、palweapon、ui 三个 CPK 拆到独立同名目录（保留 Effect 的 .pal4_cpk_meta/entries.tsv），完整审计再拆 scenedata。以下为 Windows PowerShell，新输出目录不要复用。

~~~powershell
$p = 'tools/mods/library/gameplays'
$e = 'I:/PAL4/objs/mod-s4/p11/extra'
$db = 'I:/PAL4/objs/mod-s4/p9/gameplay-audit/stock-db'
$stock = "$e/stock"; $cache = "$e/cache"
# 初次准备时用现有 pal4_cpk_tool.exe，例如：
# & $cpk unpack --source-cpk "$gameData/Effect.cpk" --output-dir "$stock/Effect"
# 以下三个读取来源的步骤在缓存齐全后都可加 --offline。
python -B "$p/extra_fetch.py" --cache $cache
python -B "$p/extra_audit.py" --cache $cache --db $db --stock $stock --out "$e/audit.json"
python -B "$p/extra_docs.py" --cache $cache --out "$e/new-documents"
python -B "$p/extra_docs.py" --offline --verify --cache $cache --out "$e/new-documents" --export "$e/new-export"
python -B "$p/test_extra_docs.py"
python -B "$p/extra.py" --offline --cache $cache --db $db --stock $stock --out "$e/new-mixed"
python -B "$p/test_extra.py" --cache $cache --db $db --stock $stock --out "$e/new-mixed"
# 签署示例（其他项目同理，hostExe 应为当前 VK CLI）：
python -B tools/mods/build.py "$e/new-mixed/projects/dbqw.ymlx_v221hq" "$e/dbqw.ymlx_v221hq.p4mod" --key $key --host $hostExe
~~~

首次联网仅取已锁定的小型图形/数据库包、攻略 ZIP，及大包的签名清单、三库和脚本文本/索引；验证外层摘要（ZIP）、清单签名、成员长度与摘要。不下载五个大整包，不读取 Music.csb，不请求原生插件发行包。审计只读取签名清单和允许的成员，不把声明文件数当运行成功。

## 8 + 1 的输出和验收

生成根含 projects/<原 ID>/、sources.json 和 store/<小写 SHA-256>，与 22 项的输出相互独立。stream/ 对应 4 MiB 固定分块、末块按实际长度；导入有分块的包时必须同时导入其 store（这里 79 个去重块，共 118497880 字节）。普通 vfs/ 为内联资源。转换时要求每项覆盖已有 CPK 成员，拒绝未改的原游戏资源、别名碰撞、PNG 被原 DDS 遮住等情况；平铺 DDS 只按 Effect 索引中唯一同名且实际在 tex/ 下的路径映射。原始路径、最终键、原版/作者哈希见输出 sources.json。

| dbqw. 后缀 | 数据操作 | 资源数 | 2501 基础精/经验 |
|---|---:|---:|---:|
|fusion_v25|14079|5|140/8|
|magic_v25|14266|5|70/15|
|shopboost_v25|12132|7|70/15|
|ymlx_v221|8764|35|60/15|
|ymlx_v221hq|8774|249|60/15|
|ymlx_v25|12058|5|70/15|
|ymlx_v25o|12965|5|70/15|
|ymlx_v25s|11812|5|70/15|
|ymlx_skill|无数据库|218|随主包|

八版使用 rules/database schema 2、独立存档分支、互斥选择。融合版怪物按 VK 真实主键表恢复，另记作者行序 monsterSourceOrder。2.21 两版剔除各 163 条全零 Skill、3 条全零 Monster 以及经无功能无引用检查的 14 条保留位，见 zeroRows、unusedReservations；同 ID 重复技能按末值覆盖并记录差异，非等价重复不在已知清单内即拒绝。特效附加项不是独立玩法，仅应随 requiresAnyOf 所列 16 个兼容主包之一启用；VK conflicts 排除其他已知套装，不会自动强制“任选其一”。

离线核验 94850 条操作、534 个资源（162 个 stream/），按签名原文逐字节重组比对；另将 live.cpp 的第二参数指向新混合输出，验证 8 套真实读库。实机需各自独立分支进 M01/1 对照 2501、触发相应特技及战后面板。映射到真实资源不等于每个已被绘制，例如 2.21 原 UI CombatOver.PNG、HpInc/MpInc 被 VK 的 RmlUI 使用与否仍待确认。

## 1 个独立资料包

dbqw.hardmode_docs 0.1.2：仅保留签名清单内 39 TXT、25 XLSX、3 DOC、2 DOCX、1 PDF，共 11912768 字节。不读取或打包安装 DLL。docs/<id>/index.json 是 UTF-8 JSON，含 schema=1、id、files；每项 path（作者原相对路径）、title（文件名去扩展名）、resource（编号 ASCII 键）、size、sha256。正文原字节不转码。--verify 逐文件核验；可选 --export 仅写新的工作树外目录，不自动打开。扩展名、路径、已知宏和嵌入内容标记检查不代替安全阅读器。宿主若接入，应显式选择导出目录，校验资源同包归属、每项摘要和安全相对路径，拒绝链接、重名和覆盖。未实现原 RW 的自动安装。

玩家可在已安装包的管理器里[导出资料 ZIP](../../manager/OFFLINE.md#安装包附带的资料)，不需要打开游戏或切换玩法。此入口使用两端共享的原生文档索引校验，与上面的开发期源码导出不同。未自动执行安装器。

## 初次审计的 15 项（历史缺口）

下列为初次审计时的限制，**不是当前未移植数量**。后续大包、继承项和冷启动脚本见[新增批次](additional/README.md)，四个规则扩展见[战斗策略](../COMBAT_POLICY.md)，分版本存档见[存档隔离](../dbqw.save_slots/README.md)。目前材料和实测范围分别查[台账](../COVERAGE.md)与[实测记录](../VERIFY.md)。

- 5 大包：foam_2nd_v26 的 35 个 .cs 和实为文本的 worldMap.csb 解码为 36 份 CP936 文本，1788 个 void 声明、218 种 gi 调用在游戏目录词法匹配。game/core/scripting/script.cpp 的 Compile 不等于 game/core/session/game_session.cpp 冷装载 LoadCsbInstance；script_stack.cpp 的根替换上限为 256 条、单体 65536 字节，不能直接安装整组模块。还需模块链接、等待/恢复和剧情回放。该版 21758 个非零 Skill 键超出 16384，ShopProperty 增行、Magic 5701 起等原键缺失。ymlx_v27、v27o、v27s 各 1987 个场景成员中 1915 个与原版一致、43 个改变、29 个原目录未命中；不能把缺失成员当普通覆盖。pal4_v28 有“原版”备份、Thumbs.db、平铺与嵌套素材及无法唯一定位的路径。game/core/mods/paths.h 限制便携 ASCII 名；game/app/combat/factory_core.cpp 的 Find 前置检查会拦截原库没有的新特效成员。需有明确虚拟新增、重名解析和表删除语义后复验。
- 1 继承包 dbqw.murong_mg_v27：三库不能脱离 dbqw.ymlx_v27 >=2.7.4 提供的场景和素材，不作为纯数据库重复收录。
- 5 原生插件：dbqw.save_slots、daoanlan.engine_ym27o、daoanlan.engine_foam26、dbqw.murong_engine、daoanlan.rewards_shared；需要各自逻辑重写和对照用例，不能仅以 VK 有独立存档或奖励入口算移植。
- 4 个 dbqw.bgm_* 未获取内容。[本地离线验签与有条件导入](MUSIC_LOCAL.md) 不代表四套原作已验证。
