# 大型与继承玩法：私有离线迁移

这里只存转换、验签及重放工具。不要将解包的原版资源、作者文件、开发私钥或成品库放入仓库。安装时逐个选择，不同时启用这些互斥的完整玩法。各自使用独立存档分支；不要把原版或其他分支的保存结果写回主档。

## 批次及边界

|项目 ID|版本|目录署名|数据库操作|入包素材（含已确认音效）|
|---|---|---|---:|---:|
|dbqw.pal4_v28|2.8.3|召唤师饭饭斯特|2395|58|
|dbqw.ymlx_v27|2.7.4|元妙两夏|16706|1987|
|dbqw.ymlx_v27o|2.7.4|元妙两夏|16706|1987|
|dbqw.ymlx_v27s|2.7.4|元妙两夏|16715|1987|
|dbqw.murong_mg_v27|2.7.0|慕容紫英|17342|1987|
|dbqw.mg_v27|2.7.1|颖藏英雄|17545|1987|
|dbqw.foam_2nd_v26|2.6.5|泡沫|30306|1597，另加 36 个文本模块|

- 前六项为常规批次。后两个 mg 项检查继承清单、原版本、基础包公钥和 ID 后合入 ymlx_v27 素材，不需要同时启用另一个完整玩法。mg_v27 **替换**先前同 ID 纯数据版，不能新增计数。其目录作者「颖藏英雄」与签名来源「原作者待考」并存，不能把目录名当作作者签名。每项的 `sources.json` 分别记录来源、签名署名、资源提供方、原始清单散列和转换签名摘要；VK 开发签名不是作者原签名。
- 不打包原版数据库；从本地库存和作者签名版本逐列求差，应用后在 Python 内逐表比对。v28 保留升级生命值等数值相等但不是外键的字段；仅排除 22 个新建且没有任何有效字段或已知引用的空怪物预留行，详见 `emptyMonsterReservations`。资源先比对原版内容，未变化的沿用原版；每个排除项都有记录。仅允许已知模型、特效与场景成员；贴图依原版相对目录、EFT 引用和签名散列消歧。新增角色提供 animations.lst，补入已有角色使用 animations-extra.lst。非 ASCII 旧特效名只编码原始查找字节，不能转为文件系统路径。
- 只认有受击字段或特效 PlaySound3DTask 事件证据的短 WAV，跨版本复用必须同名同 SHA-256。ymlx 系 35 个、泡沫 31 个已证实。WE308、WE316、WE326 以及泡沫额外的 wd019、WE322、WE327 缺证据，未取用。未取得或分发音乐、音乐脚本、原游戏包和作者二进制程序；不保证缺失声音与原版一致。
- 泡沫独立批次要求额外的宿主支持，详见下文。36 份原始文本（包括实际是文本的 worldMap.csb）按 GBK 严格解码，CRLF 转 LF，UTF-8 共 4,366,316 字节；不按扩展名直接运行。Music.csb、script.info 不作模块。仅验证文本可编译不等于剧情通关、原 CSB 指令时序等价或所有移动端路径验证通过。

## 离线重放（PowerShell，仓库根目录）

要求事先提供已验签的原始清单、数据库、非音乐成员缓存及本机原版基准（`stock/Effect`、`stock/palweapon`、`stock/scenedata` 和私有工作目录下的 `PALActor`）。缓存缺失则停止，不拉整包。无 `--fetch` 的 assets.py / sfx.py 仅做库存或证据核查。将以下路径替换为自己的隔离工作区，输出必须为新目录：

```powershell
$o = 'I:/PAL4/objs/mod-s4'
$d = 'tools/mods/library/gameplays/additional'
$w = "$o/goal/additional"
$a = "$o/p9/gameplay-audit"
$env:PYTHONPATH = 'I:/PAL4/objs/mod-s3/sdk'
$env:NODE_PATH = 'I:/PAL4/objs/mod-s1/tooling/node_modules'
$env:TEMP = $env:TMP = $w
$cli = "$o/goal/freeze3/windows/pal4_mod.exe" # 历史工具；完整预演需换成含两项扩展的版本
$inputs = @('--cache',"$o/p11/extra/cache",'--pure-cache',"$o/p11/gameplays/cache",
            '--inherited',"$a/inherited-gameplays.json",'--stock',"$o/p11/extra/stock",
            '--db',"$a/stock-db",'--workspace',$w,'--host',$cli)
python -B "$d/projects.py" @inputs --key "$o/goal/development.pem" --out "$w/rebuilt"
python -B "$d/large.py" @inputs --key "$o/goal/development.pem" --out "$w/rebuilt-foam"
python -B "$d/check.py" @inputs --base "$o/goal/legacy1" --out "$w/rebuilt"
python -B "$d/check.py" @inputs --base "$o/goal/legacy1" --out "$w/rebuilt-foam" --bulk --inspect-only
```

`check.py` 在临时目录用硬链接指向签名包，基础库和工作目录需同一卷；不运行作者脚本。它核对原始签名清单和署名、逐个重算数据库增量与资源散列、顺序拼回外置块并验证、比对模块转码，默认还运行 CLI plan 并核对锁内摘要。切换到新 CLI 后去掉 `--inspect-only` 才算解析器验收。私有成品布局为 `projects/<id>/`、`library/<id>.p4mod`、`trust.json`（只有公钥）、`sources.json`、`store/<sha256>`。安装还需合入基础包与信任项；仅拷贝 .p4mod 并不能安装全部素材。按摘要去重并核对既有块。既有验收目录名分别为 final、foam3。

## 宿主分批接入

宿主使用通用挂载层支持角色动画补集、特效旧名查找和只读音效，另提供独占的大型数据库预算和冷启动脚本模块。设备回放结果与数据转换验证分别记录，见 [验证记录](../../VERIFY.md)。

* 保持单片 256 KiB、总计 6 MiB；普通 schema 2 保留 24,576 次、技能 16,384 行、克隆 16 MiB，schema 1 不变。仅 schema 2 显式 bulk:true + vk.rules.database@2 + vk.rules.bulk@1 + vk.save.branch@1、独占数据库时，允许 32,768 次、技能 24,576 行、克隆 32 MiB。实际 4,946,738 字节，技能 21,758 行。ShopProperty 的 shop001…shop999 键按字符串保留，允许新增 shop040；布局后复查商店、AI、技能、掉落和配方引用。转换时已校验 17,167 个非空引用，不表示所有游戏语义都被静态覆盖。
* `vfs/script-source/<小写模块名>.as` 只收签名内联内容，需 vk.story.module@1、vk.resource.overlay@1 和 vk.save.branch@1。最多 64 个，每个 768 KiB，合计 6 MiB；拒绝与同名 CSB 或节点编辑重叠。脚本会话固定冷启动挂载代，普通、计时和怪物实例按原始模块名取源，无映射时保持 CSB。禁止源内全局初始化和导入，编译错误不能静默切回原作；只在挂载受信且隔离的开发配置使用。源函数服务等待和显式步进不代表恢复了每个 CSB opcode 108。
* 上级目录的 `live.cpp` 按既有数据库测试链接，参数 `<gamedata> <final> 6`、`<gamedata> <foam3> 1`。`pal4_mod_script_source_tests`（上级目录的 module_tests.cpp），参数 `<foam3>/projects/dbqw.foam_2nd_v26/content/modules`，只执行自建的小型等待、代际与拒绝夹具，作者模块只按真实入口编译，不调用。另须冷启动检查 M01/1 怪 2501（泡沫 70 HP、15 XP），切图、存读、卸载回原版，以及缺块、同名冲突、未声明能力的拒绝。签名、解析、编译、实机四项分别记录，不互相替代。
