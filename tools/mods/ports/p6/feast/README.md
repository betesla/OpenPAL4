# 花间宴 · Android / VK 本地试玩转换

P7.3 脚本版花间宴与独立三人无座反例见 [DIRECTOR.md](DIRECTOR.md)。以下保留 P6 旧包复验。

只读两份用户提供的 1.2.8 分体归档（舞台、选角）和 1.2.9 作者源码的数据。并非重新运行或再发布 RW 包。验签、解码使用 Windows MSZIP，不加载 DLL、不执行归档脚本、不访问网络。五个原有 MP3、160 个 DFF、贴图、待机和服务动作以原始输入为准；不向仓库提交素材、签名或私钥。原始曲目声明留在输出 notices 并随工程资源打包，限私人测试。

## 复跑

从工作树根，使用带有 cryptography、numpy 的本地 Python、Node 依赖和现成私有 MOD 工具链：

```powershell
$env:PYTHONPATH='I:/PAL4/objs/mod-s3/sdk'
$env:NODE_PATH='I:/PAL4/objs/mod-s0-lab/tooling/node_modules'
$env:PYTHONUTF8='1'
$env:OPENBLAS_NUM_THREADS='1'
python -B tools/mods/ports/p6/feast/extract.py
python -B tools/mods/ports/p6/feast/pack.py
python -B tools/mods/ports/p6/feast/check.py
# 使用支持新版互动模板的 CLI（非旧的打包用 CLI）
python -B tools/mods/ports/p6/feast/verify.py --host $cli
# 从首版私有工程再生成 1.2.11；只换归档，store 仍取自 feast。
python -B tools/mods/ports/p6/feast/upgrade.py
python -B tools/mods/ports/p6/feast/verify.py --host $cli --root I:/PAL4/objs/mod-s4/p6/feast3
```

固定本机目录见 extract.py、pack.py。先在独立生成目录完成转换，再建立签名工程。重跑会替换同一生成目录的自动生成工程和该测试包。仅改面板、台词或镜头时不必重新抽取。check.py 应在未禁用 Python assert 的环境运行，逐项读取本地工程实际引用块、DFF 层级与纹理、ANM、全部 PQ30 轨道及音频，不能代替宿主签名验证、实际 GPU 播放和手机操作。

输出 `I:/PAL4/objs/mod-s4/p6/feast/`。将 library/local.feast.p4mod 与对应 trust.json 中的 local.feast 公钥加入同一测试管理器，启用 pal4.base + local.feast。不要覆盖其他 MOD 信任；需含新版 SceneCatalog、UI 和场景加载器的运行端。完整 store/ 放入 Android 私有 files/mods/store/，不是 live/store，散列名不能重命名。1536 个流式描述，1488 个唯一块共 531066623 字节。模型与动作按选中场次加载，未获许可不可分发。

## 手动试玩

* 陈州倚栏歌榭 Q04/CN11、CN11Y。打开右上 MOD UI；只有本房间有入口。走到月桂（场景原 NPC 4041）旁点「月桂」，或直接点「花间宴」。不覆盖 Q04.cs，原版闲聊仍走原交互。
* 走近正对楼梯的两桌，按屏幕显示的最近坐垫入座。可先点「邀客」在菱纱、梦璃、紫英、送客间循环；同席自动坐在同桌相邻垫。入座后可对饮、闲聊、评曲、邀舞或起身换席。
* 点曲名，六名角色依次入场。点姓名选中或取消，已选显示 +，最多五人。换批保留选角；同名不同造型不同时出现。同席应邀后也必须抽到才能登台。
* 核价仅预留；撤回不扣款。付款时才载入相应的角色动作、完整音频及镜头，成功后记入该包账本，不覆盖原版金钱。曲费按角色每位 10 至 1000 金；每次撒钱 10 金。曲终回到席上。可暂停/继续、停曲再确认、看账单、喝酒/斟酒、切换席间/舞台镜头，席间可单指拖动画面转头。离席恢复探索。
* 控件以 800×600 逻辑坐标锚定左侧，两列八行。手动复验可按：进房走近席位→花间宴→邀客→入座→选第三曲→点1人→换批→核价→撤回→核价→付款→切镜头→暂停继续→打赏→停曲确认→改选五人→离席。检查运行日志 `stage audio rendered`、`venue commit`、`stage exit` 及余额变化；离场后再走动确认无残留控制或场景演员。

## 实现与边界

* P5 互动模板继续支持。新增可选 interaction.roster/songs/guests、局部 role 动作表与同包 scene 面板；签名和资源归属按锁校验。脚本只接收动作编号，库存与加载权仍归游戏。PQ30 使用 30 Hz 稀疏骨架、量化旋转差分和根平移，zlib 解压有上限。运行端转成原生 ANM 再校验、渲染，不占用原角色动作槽。手工生成的 ANM 将初始键的 -1 前驱规范为 -36，避免 HAnim 误判自引用。
* 演出进度来自 SDL_mixer 实际渲染的 PCM 帧，而非游戏帧计数；演出期间压低场景 BGM，退场恢复。镜头用原 V00–V04 的机位、相对原点与切换记录；原始 CAM 不含脚本停留时长，按剩余时间分配，并按人数与桌侧调整。
* 1.2.11 另带 160 段 C02、楼梯走位、按桌侧设置的舞台中心、同席转向、杯壶的刚体模型和手腕挂点。Android 已验证双人演出、一次扣费、音频播放和退场。升级前的 1.2.10 杯壶缺少 BinMesh，不可再用。当前并非原 RW 逐帧重放：使用场内触控入口而非注入 NPC 对话；仍有楼梯寻路避让、双队退场、弹簧链、注视、酒线和金币粒子差异。原场内 NPC 可能与演出重叠，切镜可能看到场景外黑边；未逐个验收全部舞者、道具手势及镜头。
