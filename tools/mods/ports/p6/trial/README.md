# 色关：帐里人（VK 私人复刻）

P8 入口：[可组合剧情、临时战斗、普通续点、三包实测](p8.md)。P7 独立示例：[原生选择与全新肖像](choice.md)。

**入口**：须臾幻境 M10/1，进度 61002。交齐 99 坛后，在池边按“互动”，不是走入池中央。用原 99 酒档，西南池沿可落地的实测坐标为 (-85,-3,-70)。另一条路是原倒计时耗尽后完成原版流程。两条路都由原脚本进入 shiyi001，在仙翁说完 42546 后分流。**不要直接加载 M10/10**，这是获胜后交还财关的目的地。

## 复刻边界

* 源是本机 pal4plus-mods 的 007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22，北风7P 0.1.6。工具从该提交读两段脚本、原作者的资产派生逻辑、四张肖像、衣纹、原创曲、镜头、62 条语音。两种交酒台词二选一，单趟胜利播 61 条。素材与派生包限本地使用，不提交、发布或上传私钥。
* 不覆盖 M10.csb，不改酒的累计公式或背包，不安装 RW DLL。0.2.0 要求入口 giCameraRunSingle("007",true)、交还处与财关跳转的淡出/淡入分别唯一，不再固定序号。首次过场在官方酒关镜头中发生。普通续点位于闺房前；临时队伍、房间和虚拟机栈不写入主档。
* TD09 用 XN09 私有实例表达：在原版 BSP 上按原作者的校验与几何调整移除小桌，借用原场景贴图和碰撞，不动柳府正常场景。20 个 CAM 记录通过原相机轨道播放，包含 3 个非阻塞缓动。演员使用原 ANM、变体表情和真实动态实例。走位时长由两段短步时间线指定，不调用原队伍寻路；闭眼替身与换装用私有演员切换，接弓使用 JQD/JQD1 及原作者变换。0.2.0 的 27 句自定义肖像直接用四张独立 PNG，不再给整个游戏覆盖四张图集。
* 召唤 2586，模板 2585，HP 3600；原技能 5756、5856 及附属 7756、7856 原样派生，不覆盖数据库。B08 派生 DTG 的攻击 AMF 一并装入。按原作满精、神，真实单人出战角色 1001，战斗场景 M04，P39、CA7、CA13。原生战败走 Game Over，不主动写胜利；胜利撤掉战斗覆层，播三句送别。保留原 CSB 的清场、复队可见性及 61003 写入。后置节点仅在同一上下文成功完成试炼后接管最后淡入，调用 giArenaLoad 前往 M10/10，由原财关脚本推进到 61005。禁用 MOD 不再触发两个节点。
* 没有打包第二份正式游戏或世界、数据库、原版 101、原版弓。包内含衍生素材、语音与原曲，不等于可再分发授权。私有测试资料必须在代码树之外。

## 本地生成与验收

在独立 VK 工作树根执行。需要 Python 3.11+、Pillow，Node 与通用 MOD 工具链；Windows 真机输入另需 psutil。以下变量指向本机授权资源：$tool 为已有 PAL4 CPK 工具、$data 为 gamedata、$repo 为本机原作者仓库、$refs 为树外新目录。只读原包，目录不复用，不用 clean。脚本不会通外网。

~~~powershell
& $tool unpack --source-cpk "$data/PALActor.cpk" --output-dir "$refs/PALActor"
& $tool unpack --source-cpk "$data/database.cpk" --output-dir "$refs/db"
& $tool unpack --source-cpk "$data/PALWorld/Q03.cpk" --output-dir "$refs/world"
$trial = 'tools/mods/ports/p6/trial'
python -B "$trial/package.py" --repo $repo --refs $refs --key $privateKey --host $cli --base $official --output $out
python -B "$trial/check.py" $out --host $cli
~~~

$official 指向同代官方 library 和 trust.json；$out 为树外全新输出，私钥须在二者之外。CLI 和 Android 端都需包含新节点解析器。check.py 对真实 .p4mod 字节检查覆盖与引用，离线走满酒/超时 × 胜/负/逃六种控制流，--host 另验签及预检。此检查不等于实战。不要只更新素材而保留旧客户端。Android 用同一 library/beifeng7p.dream_trial.p4mod 和签名者身份安装，进入游戏前冷启动新章节。

经主代理调度后，Windows 可从原 99 酒档运行同一签名包：

~~~powershell
python -B "$trial/verify.py" --exe $player --data $data --profile $out --slot $wine99 --output $run --until fortune
~~~

脚本仅给它自己启动的隐藏 SDL 窗口发 Space；从不改敌方 HP，不注入战斗结果。--until room / fight 可以定位前半段；--expire 需使用配套 94 酒档，且只在一次性副本把倒计时调成 6 秒。--read 仅读取已有证据。P7 的 --expire --until room --isolate-gate 仅用于隔离原版超时前置战，使用测试战斗辅助后在首镜头停止，禁止当作正常通关证据。跨进程检查点另见 [P7 验收手册](../../P7.md)。完整验收要求看到真实签名媒体、单人战斗 2586、回收房间、官方 61003 以及财关地图正常回控；手动败北需要另核对不推进。手机仍须实测按键、相机、肖像与音频。
