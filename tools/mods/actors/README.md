# S5.2 · 角色与旅程

**真实外置模型**：见 [柳梦璃泳装的开发、签名、HTTPS 安装与实机对照](SWIM.md)。这条路径读取已验签的 DFF、阴影、PNG 和 ANM，不是下方的 `demo.costume` 乘色示例。

[demo.costume](demo.costume/mod.json) 是独立作者资源包，不替换 S4 的 demo.wardrobe。
按普通 build.py 流程用作者密钥构建；在 profile 中启用，经宿主验签后读取 actors/wardrobe。
作者示例只含声明，不分发模型、动画或原版数据。来源的 package、author、digest、lock 与 generation
均来自宿主回执，不信任内容中自述的署名。

启用 PAL4_MOD_ACTORS 时，在有当前配置代次的播放器线程保留
auto lease=pal4::actors::Mount(pal4::mods::GetContent("actors/wardrobe"));
至本轮运行结束。无包时不装配。切换已签名配置后重新进入播放器；不修改原始 DFF 或存档。

* VK：ArenaSource 按 PALActor DFF 共享所有权记录模型名，探索、战斗、剧情由
  LibrwActorRenderer 处理同一个规则。冻结快照后、准备 GPU 调色板前，按模型和可选的精确动作名
  叠加姿势（骨骼及其子树）和 skin 平移；阴影借用主骨架索引，不染色。
  tint 仅乘可见绘制项的 RGB，保留 alpha、UV，提交后恢复；不改碰撞、脚本坐标或原始动作。
  示例 101、102 为蓝色，101 的 C01 另加绿色系数 0.9 和第二骨骼抬高。重启关闭后不再叠加。
* 未登记的 CPU 样本：PlayerRoster::Prepare 在新实例上合并 material 通道；
  ActorPlayback::SampleFrames/Sample 保留原样本，在独立缓存传递姿势、CPU 蒙皮、顶点和法线。
每个播放器独立，以动作、时间、混合和采样修订为键，命中同一帧不重复计算；失败保留上次有效批。
已登记的 VK 模型不走第二次 CPU 叠加，CPU 的 normal 和 material.channels 不是 VK 着色器参数。

### VK 实际提交回执

用当前源码重新构建 services/catalog.py 的签名套件，并按 services/live.py 跑私有回放。
完成后执行（无需启动游戏）：

    python -B tools/mods/actors/verify_draws.py --sets SETS --output LIVE --names classic four --require scene combat

SETS、LIVE 分别是上述两个脚本的输出目录。可加 chain；去掉 --require 可查看各组实际出现的上下文。
核验锁、真实命中与 player-001/actor-draw.jsonl 中的外观和姿势策略，打印
context → [model, action, prepared]。prepared 表示准备了调色板行，不代表帧率。
普通运行不记录；可显式设置 PAL4_MOD_ACTOR_TRACE 指向新文件。记录按锁、模型、动作、输入上下文、
阴影和调色板状态去重（每线程至多 1024 项），不是帧计数。story、dialogue 只在对应输入状态出现时
认定，战斗回放不能代替完整剧情；classic 与 four 还差队伍和演出配置，不作单因子像素对照。

单因素三次冷启动（需 Pillow、S3 开发版 VK、M01 测试档、全新私有输出目录和绝对路径）：

    python -B tools/mods/actors/compare.py --host HOST --sets SETS --exe VK --data GAMEDATA --slot TEST_DAT --output NEW_OUTPUT

使用 SETS/four 的两个原签名包和公钥，在私有目录重算三份锁，仅切换是否启用 demo.costume。
沿用 S3 每次重新枚举 4K 测试屏、隐藏运行、隔离输入存档。核验真实的探索和战斗提交、
同输入同随机流与结算，输出 initial.png、combat.png 和 comparison.json，报告相对原始帧
的 RGB 差异边框。加 --exact 要求两个画面都出现差异且关闭后逐像素还原；默认不以边框当作
像素一致证明。只读复查使用 --sets NEW_OUTPUT/sets --output NEW_OUTPUT --names classic costume restored。

其余宿主接口与上述自动接线分开：

* Service::Bind(catalog, requiredActions) 要求固定代次的实名资源表，键对应示例中 model.* 和
  shadow.*。由资源宿主提供实际骨架身份、动作全集和主/影资源，不能拿主模型充当缺失阴影。
  三组场景和所有动作预检成功才替换 Current()；保留返回的共享租约即可跨场景用
  SampleScene(scene, action, seconds) 对身体和阴影做同一姿态采样。
* Select(view, current, trigger, camera, legal) 返回控制者、原任务触发者、观察者，
  不重排队列。仅探索可选择合法候选；剧情、受击和菜单让出，恢复探索时重新判断。
* Journey::Begin 使用基础包核准的目标、任务进度、资格与唯一令牌；测试传送不走旅程。
  Advance 接收 ready/arrive、skip、coldFailure。到达前释放控制，消费令牌后回调一次，
  回调在同一旅程实例内不可重入重发。不是跨进程持久事务；宿主须以该令牌独立保存到达结果。

独立测试 game/tests/mods/actor_extension_tests.cpp 链接启用上述开关的 pal4_portable_actor，
参数 tools/mods/actors/demo.costume/content/actors.json。测试用自建单骨骼网格、90 段合成动作
和署名回执夹具，复用真实 ActorPlayback、SampleActorClipFrames、SkinActorFrames。
另测 DFF 共享身份、原生快照、C01/C02 切换、阴影、透明度和卸载。它验证接线与回退，
不等于签名验收、完整剧情模型或实际地图到达验收。
