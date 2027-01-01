# 北风7P 两件 RW 作品 → VK 私有接口试移植

这是用现有 VK 包格式和 VM 检查可迁移边界的作者工具，**不是两件完整作品的 VK 发行版**。代码库只放转换器、TS 规则和验收脚本。私有签名、配音、角色、剧本、镜头和生成物均在树外；不要分发。作者签名验证与本地重新签名是两道不同的检查。没有加载原生 DLL、歌曲或原版游戏，没有更改基础包。

## 复验

使用 Windows、Python 3.12+、NumPy、cryptography、Node、当前 VK SDK 的 TypeScript 和 Windows 自带 MSZIP。固定输入如下，以新目录重建。需保留 `private.pem` 仅供本地后续签名，不把私钥或整个输出目录交给管理器。

```powershell
$env:PYTHONPATH='I:/PAL4/objs/mod-s3/sdk'
$env:NODE_PATH='I:/PAL4/objs/mod-s0-lab/tooling/node_modules'
$env:PYTHONUTF8='1'
$cli='I:/PAL4/objs/mod-s4/vm/pal4_mod.exe'
$lab='I:/PAL4/objs/mod-s4/p4/events'
python -B tools/mods/ports/events/port.py --repo I:/PAL4/projects/pal4plus-mods --releases I:/PAL4/舞台MOD/花间宴-1.2.8 --out "$lab/new" --base I:/PAL4/objs/mod-s4/p3/official2 --host $cli
# 已建目录可单独重复，不生成新密钥：
python -B tools/mods/ports/events/verify.py $cli "$lab/new"
```

只导入 `library/local.*.p4mod`，按 `trust.json` 的对应 **完整 ID** 固定本次测试公钥。三包各自只依赖 `pal4.base ^1.0.0`，profile 无额外选择。除非显式传入 --key 指向原作者测试私钥，每次重建会生成另一把密钥，不要覆盖原有信任。验证脚本用 CLI 原生 plan、带锁 activate、同会话 service.json、resource、ui.action 及停用这三个包后的拒绝和过期检查；输出 lock.json、verified.json。stage.json 列出作者签名清单和实际使用的各文件摘要。仅 CLI 验收，不代表进入过地图、声音播放或 GPU 绘制。

## 输入证据和执行范围

本机 pal4plus-mods 的 `origin/host-v2` 固定提交 `007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22`。以下“发行摘要”来自该提交的 `feeds/<id>/update.json`，用于辨别不同输入，并非已下载校验这两份 ZIP。脚本按提交直接 git show 取指定源文件，不执行外部包代码。

### M07 · 色关：帐里人

* `beifeng7p.dream_trial` 0.1.6 发行摘要 `3f6667da93371eb6eac139da749840b50f9adbe0ad6416a67eb47a71273ec569`。实际输入为 `source/content/beifeng7p.dream_trial/` 下 briefing.cs.inc、scene_entry.cs.inc、voice/lines.json 及 62 条对白录音、8 张 appearance 图、camera.py 的 SHOTS/MOVES、deity_boss.py 的 TRIAL_ROWS 原表增量。以对白逐字关联录音，不按文件名排序猜测。包内资源前缀 `events/dream/`，不把原生脚本当成可执行入口。
* `local.dreamtrial` 的服务协议示例：激活后发送 `{"op":"service.json","api":"local.dreamtrial","version":"^1.0.0","handler":"trial","value":{"op":"enter","jars":99,"leader":2}}`。调用方必须是原酒关结算点；少于 99 时只在已超时打赢酒仙翁后传 `winePassed:true`。随后 value 用 `{"op":"next"}`。返回逐句文本、立绘代号、镜头、真实配音键与转场 then；收到 battle 后必须传 `{"op":"battle","victory":true}` 或 false。61 句胜利路线恢复领队并返回 M10/10、61003；失败到第 58 句后结束、不写财关。两路合计覆盖 62 个录音句柄；未播放音频。
* 不在游戏里自动拦截酒关。作者 build.py 需要 CS 1.3.0 的 M10.cs（SHA-256 `6e915b968ea23985c4202f6231c24063a56104b41f0f5967ed2083b59e38b046`）；本机 Rescirpt 那份为 `74a6f2f2dff00ba18769366cd6447579712eff2c34dfe3cdac8db1a63307717b`，不可直接套用。VK 原版 CSB 的 func7002 已含物品 3253 累加到 maze_var2 的运算，详见[字节码复核](../P5-gap-review.md)，不要重复打文本修复。仍需实测交酒分支并接入 shiyi001 机位 007 之后的事件。[P4](../P4.md) 支持常量调用参数补丁、等待、对白和临时队伍战斗后继续，不等于任意分支或局部变量改写。Q03/TD09 私有房间（源 XN09）、DTC/DTY 替身、音画同步、2586 数据库增量和原酒关入口未接入。服务只报告这些动作，不伪写地图、战果或存档。

### M09 · 倚栏歌榭·花间宴

* `beifeng7p.dance_stage` 1.2.9 合包发行摘要 `7ec40aa5a38d6d0aec11a65bdec66b38e91347d7fb6352d7b3cc41882782207f`。本次使用该提交的 cast.csv、banquet.py、realtime/feast.inc、dance_bank.py、realtime/bank.inc、motion.py 规则与本机 **1.2.8 双包版** dance_stage / dance_cast；不是 package_129.py 指定的 inputs_128.json 七个分包，不声称验证过 1.2.9 全包。分别以作者 P-256 公钥验证原始 mod.json 的 mod.sig，逐项检查读取资源大小与 SHA-256，不提取 DanceAudio 或 DLL。
* `local.feast` 提供 `api:"local.feast",handler:"feast"`。value 的 op 依次可为 roster、draw（seed）、toggle（id 为 cast.csv 一基序号）、play（song 0–4、gold）、tip（gold）、leave。160 个造型，同族不重复，六人一排、重抽保留入选、最多五人、阵位与按人计价、不足拒绝、重复付费拒绝、10 金打赏。种子用于复现抽样，不保证 RW 随机序列相同。debit 是请求，不是写入游戏钱包的收据；选角不驱动下述独舞。不接管月桂 4041 的 Q04.cs、陪席、宴会饮酒、行走、钱袋与原生弹簧。
* `local.feaststage` 为可选真实舞蹈切片。直接读取 2_0..2_4.dma（柳梦璃 DML 的五段 30 fps 骨骼数据），解 MSZIP、逆平面排列和旋转差分，按 172 骨原层级写入稀疏 ANM；校验前驱、时间、姿态及每条轨道的结尾。首帧前驱使用 librw 原生空指针哨兵 -36（字节偏移），不能用 -1；后者在 hAnimFrameRead 中按 36 向零整除，getNumNodes 会误读成 0 个骨骼。verify.py 仿照原生算法另验首个指向 0 的前驱恰在第 172 号键。读取 Q04/CN11 的 V00..V04.cam，逆算眼点并保留每个原机位；.cam 无硬切前的 giWait，缺失的时间由剩余时长分配，镜头节奏不保证原样。没有音乐或替代曲。使用作者舞台初始坐标 (-66,-38.88,-45)，未叠加宴会模式的相对位移。
* 在私有测试分支进入 **Q04/CN11** 自由探索，打开扩展面板，点击「舞1」至「舞5」，对应「停1」至「停5」退出。其他地图不启动。检查日志 `stage control key=scene/feast0`、clip 与采样时间以及对应 actor.asset；回主菜单停用并重启再核对原动作。未验证这些实机步骤。
* 0.2.0 改用[私有演员注册](../../scene-timeline.md)，直接使用作者原 DML.dff 及四张 DML 贴图，五段动画名为 solo1 至 solo5。不再读取或占用 106 动作槽，不要求任何 CPK 角色拥有相同动作名，也不替换主模型和阴影。舞台演员走时间轴动态渲染，不含独立影模或弹簧挂件。普通探索/战斗角色仍由玩家选中的全局资源包提供。原来占用 Z 动作槽的 0.1.0 不应同时安装。

### 带霁月流萤的真机验收

以下生成的 **测试专用** 同 ID 包额外提供 M01/1 自动演出。不要装入正常玩家目录，也不要与不带测试地图的同版本包混放。使用私有输出位置和可信的测试公钥；若先生成、后更新原生宿主，可先追加 --build-only 签名，再用新宿主运行 verify.py。

```powershell
$test="$lab/new-test"
python -B tools/mods/ports/events/port.py --repo I:/PAL4/projects/pal4plus-mods --releases I:/PAL4/舞台MOD/花间宴-1.2.8 --out $test --base I:/PAL4/objs/mod-s4/p3/official2 --host $cli --key I:/PAL4/objs/mod-s4/ports/events/v1/private.pem --test-map M01/1 --outfit I:/PAL4/objs/mod-s4/ports/outfit/installed3
python -B tools/mods/ports/events/verify.py $cli $test
python -B tools/mods/ports/events/play.py --root $test --output "$lab/run-new" --fixture I:/PAL4/objs/mod-s4/ports/m01 --exe $vk --data 'D:/Steam/steamapps/common/Chinese Paladin 4/gamedata'
```

verify.py 使用锁中实包摘要读回 DFF、PNG 及 ANM；旧角色 122 个资源应仍归四件霁月包，切回后舞台句柄失效、106 保留。play.py 只使用已有开发 Player 的私有 10.dat 副本、自动重新枚举 4K、隐藏窗口和独立日志。M01/1 中五个动作各从第 26 秒采样，5.5 秒后退出；断言五个不同帧、时钟、渲染器移除回查、106 模型和 Z01 来源、含角色 1003 的实际战斗事件和输入未改。旧布局第五行压到小地图，示例上移 70 个逻辑单位，退出演出后检查全部 10 个按钮的命中及遮挡。输出 proof.json 和帧图；帧图仍须人工检查模型、相机遮挡及姿势。Android 共用同一内容协议和 C++ 装载器，不能用上述 Windows 验收代替 Android 实机证据。
