# P5.2：同一份场景模板按实际选角建场

这是花间宴演员和交互的私有验收包，**不是花间宴完整移植**。仅在树外生成签名与作者数据。沿用 [P4 源校验](../../events/README.md)：北风7P 1.2.8 舞台与造型双包，P-256 验证清单、逐文件摘要验证，未提取歌曲或 RW DLL。5 人来自造型表 1、2、3、4、19，分别 DHS、DML、DTH、DZY、CBG，输入为各自的 DFF、PNG 和第 3 段真实 DMA（30 fps），不是复用同一模型换五个名字。四种配置具有相同包 ID 和密钥，**不要混装或公开**。

## 复验

从工作树根运行；原始输出和私钥不提交。这里的 $cli、$vk 必须是更新后的 CLI 和 VK 玩家，对应动态库同版。每次重建选一个新的输出根。

```powershell
$env:PYTHONUTF8='1'
$env:PYTHONPATH='I:/PAL4/objs/mod-s3/sdk'
$env:NODE_PATH='I:/PAL4/objs/mod-s0-lab/tooling/node_modules'
$f='I:/PAL4/objs/mod-s4/p5/feast-new'
$tool='tools/mods/ports/p5/feast'
$a=@('--releases','I:/PAL4/舞台MOD/花间宴-1.2.8','--base','I:/PAL4/objs/mod-s4/p3/official2','--key','I:/PAL4/objs/mod-s4/ports/events/v1/private.pem','--host',$cli)
python -B "$tool/prepare.py" @a --out "$f/test" --test
python -B "$tool/prepare.py" @a --out "$f/broken" --test --broken
python -B "$tool/prepare.py" @a --out "$f/manual"
python -B "$tool/prepare.py" @a --out "$f/audio" --test --audio 'I:/PAL4/Mods/LM107/all26/release/host-v2/source/content/beifeng7p.dream_trial/voice/audio/dtrial_mengli_043.mp3'
python -B "$tool/verify.py" --host $cli --root $f
python -B "$tool/play.py" --root $f --output "$f/live" --fixture I:/PAL4/objs/mod-s4/ports/m01 --exe $vk --data 'D:/Steam/steamapps/common/Chinese Paladin 4/gamedata' --cases 1 3 5 cancel broken audio
```

- verify 检查四个互斥包的真实 plan、同一代激活、TS 选角收据、非法人数、停用；它不证明绘制。单元入口为 pal4_mod_scene_timeline_tests。
- play 使用私有 M01/1、106 领队、60 文测试档的只读副本，逐进程重新枚举 4K 并清除继承的显示器。只有自动测试输入与测试种子同时开启才接受 PAL4_TEST_SCENE_INPUT，执行的仍是包内签名处理器。测试限定价每人 10 文，打赏 10 文。检查预留、重复确认与重复打赏、动态演员实际采样与移除；取消及第五个 ANM 截断的负例均不得产生扣款回执。audio 使用独立的作者纯对白作为同步探针，不是作品配乐。SDL_AUDIODRIVER=dummy 运行真实 mixer，验证暂停、跳至 1100 ms、恢复及连续 PCM 进度；不等于扬声器或真机验收。
- manual 在 Q04/CN11 点月桂、席位、置物、人数、预留、开舞。实际收费按上述 5 人分别 1000/1000/1000/1000/800；测试窗口与普通入口互不替代。只支持文档中列出的演员和一支舞。NPC 由舞台实例 308 显示，席位为 101 坐姿，置物使用原版 M001；不是在原始 4041 对话脚本插入分支，不复刻原生酒具、楼梯进退、全部 160 造型或五曲宴会。

## 通用协议

在正常 scene/<名> 文档列出全部候选演员，增加 interaction 对象。每个角色 ID 只绑定一次；运行时只实例化 NPC、所选席位、可选道具及已选演员。同场相同私有模型与动作集合复用 Actor 不可变数据，时钟与实例矩阵独立。

```json
{"npc":"host","seats":["seat1","seat2"],"prop":"sign","gap":39,"tip":10,
 "cast":[{"id":"dhs","price":1000},{"id":"dml","price":1000}]}
```

- 必须指定 map，禁止自动启动收费场景。controls 中 npc、seat、prop、cast、reserve、confirm、cancel、tip、stop 各绑定唯一同包 ui.actions 方法。NPC 发起交互，seat 返回一基席号，prop 返回开关，cast 返回至多 24 个候选的正整数位掩码（最多 5 位为 1）。演员按选中顺序居中，间距 gap。作者可用 TS/Wasm 自定抽选规则；样例用可复现的 2、13、31 三个掩码。view 非零从席位看舞台，零恢复编排机位。
- 同一签名包需声明 economy/venue/<包 ID>，内容为 {"schema":1,"maxDebit":5000}。预留占用章内可用余额但不改库存；确认仅在演员、资源和首帧均就绪后写入自己的 LayerLedger。回执序号基于该层已有记录数。取消、退出、换图、建场失败或代次失效释放未提交预留。打赏用单场严格递增正整数回执，重发相同序号不重复扣款；样例只发序号 1。已提交交易不会因普通离席自动退款。正常分层存档保存 venue.1 数据，停用则不投影该层；不直接写原版存款。
- 可选 audio 是同包 vfs/scene-audio/<包 ID>/<短名>.mp3 的短名，不能搭配循环。挂载有音频的演出必须有真实通道，不能用模拟帧累加冒充。播放以 SDL 实际处理的 PCM 帧推进；pause、resume 和 seek 通过通道确认，未确认不得推进到目标位置。
- audio 测试还绑定 `media/track/banquet`，验证 intro / finale 和字幕，不把标记当成可重复执行的收费事件。参见[媒体轨](../media/README.md)。
