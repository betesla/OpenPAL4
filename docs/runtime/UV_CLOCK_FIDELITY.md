# UV 增量时钟与资源生命周期验证

状态（2026-11-09）：旧绝对时钟反例已由独立的逐材质增量播放状态修复。
5 条原动画、60,035 个连续更新采样的时钟与矩阵逐位通过。完整原版帧与
原激活条件验收仍未完成，未放宽门槛。

`GameResourceManager::UpdateAndRenderClump` 按资源激活条件调用共享
`RwDictSchema::Update`；该函数按实际去重材质列表，依次执行
`AdvanceUVAnim(material, elapsed * time_scale)`、`ApplyUVAnim(material)`。
原 native 边界调用公开 `RpMaterialUVAnimAddAnimTime/ApplyUpdate`。
修复前跨平台 `SceneResource::Prepare` 以统一绝对秒数调用
`UvAnimationDictionary::Evaluate`，每次重建插值器并对绝对时间求余。

## 已执行的反例

新增 SDK oracle 的 `--incremental` 模式，在同一真实插值器上连续调用
`RtAnimInterpolatorAddAnimTime`，不在每次样本前重新绑定动画。原有绝对时间
模式保留，输出新增浮点位值。`pal4_uv_clock_probe` 使用当前生产 evaluator
和同一原 UVA、同一输入浮点位模式，记录统一绝对时间求值。

对 Q01_water.uva 的3条、Q01_sky.uva 的2条原动画，依次使用：
`0, 0.1, 0.2, 0.7, 1, 25, 100, 1, 0, 3*duration+0.25`。
两端输入 float32 位值逐项相同，前9次矩阵逐位一致，最后一次5条均分叉：

- 水面周期33.3333359秒，SDK当前时间28.2499924；绝对时间228.25的求值
  与其V矩阵分量相差3～4 ULP。
- 天空周期166.666672秒，SDK当前时间128.249954；绝对时间628.25的求值
  与其U矩阵分量相差2 ULP。

这是公开API受控输入反例，不是原游戏实时帧重放，不能推断每个普通帧已分叉。
也不证明任意一条标准求余表达式就是SDK的完整行为；不得按最终结果覆盖矩阵。

证据：
`H:/PAL4/artifacts/librw-original-targets-20261107/actor-uva-lifecycle-20261109/clock-comparison.json`。
`clocks/` 保留SDK原始输出、跨平台输出及命令日志。旧样本与本反例分别保留。

## 后续真实接线要求

状态由实际资源／材质更新所有者持有，并在原更新阶段推进，不能从渲染次数
或统一世界绝对秒数反推。复用 librw 插值和矩阵接口，核验循环、零增量、周期
端点、多周期增量及普通小步序列。以实际材质身份处理共享，不能按动画名合并。
图形上下文重建保留CPU动画状态，暂停重绘不推进；检查点必须恢复真正被消费
的状态。SDK当前时钟和矩阵逐位通过之后，再接入原激活条件并做原版／跨平台
同输入帧对照，附并排和绝对RGB差异图。此项与待确认BOX范围无依赖。

## 当前实现与已执行验证

生产 `ChapterSceneRenderer::LoadArena` 只消费 `WorldUvAnimations` 提供的已应用矩阵。
后者在显式模拟更新中使用共享 `RwDictSchema::Update`，按真实材质身份与遍历顺序
去重调用 librw 公开 UVAnim 接口；相同动画名的不同材质不会共享时钟。
绝对时间求值保留在明确的 `LoadArenaForDiagnostics` 冻结夹具入口，不作产品回退。

`ArenaSource` 从原 CPK 读取 UVA 到共享不可变字节，供 CPU 播放和真实 DFF 流读取
使用。`WithCurrent` 在流读取期间设置真实 librw 字典，并预先检查绑定名称，返回或
抛异常均恢复前字典；避免依赖库的 dummy 动画。该回调不可重入动画适配器。
检查点保存每个槽位的时钟和已应用矩阵，恢复重新创建库对象。绘制不推进时钟。
上下文退役前先保存数值并释放库资源，新引擎建立后恢复。

本次证据目录：
`H:/PAL4/artifacts/librw-original-targets-20261107/uv-playback-20261109/`。

- `long-comparison.json`：Q01 水面3条、天空2条，各12,007步，其中连续12,000步
  为相同float32的1/60秒，另含零增量和多周期跳跃；60,035点输入、当前时钟和
  六个矩阵分量的位值零差异。参考由匹配SDK公开插值API独立产生。
- 时钟探针同时检查同名材质独立更新、只读访问、检查点后连续更新、失败恢复不改变
  旧状态、过大步长拒绝与字典外观对象销毁后的播放寿命。
- 材质克隆测试检查UV矩阵独立所有权、MatFX借用指针重绑定、源材质先销毁，以及
  外部借用矩阵保持借用语义；不宣称SDK克隆全部语义等价。
- `chapter-final/world-uv.json`：真实CPK的生产owner与GPU消费者，重绘不变，暂停恢复
  后下一步一致，恢复前后RGBA完全一致。此项在同一GL引擎内执行，不等于EGL重建。
- `chapter-final/image-comparisons.jsonl`：历史环境图零差异；带角色与UI的图仍各有117像素
  差异。历史门槛仍失败；所有图片另附并排与绝对RGB差异图。

### 仍需完成

新增场景解析路径的13对DFF/UVA，材质身份、遍历与去重列表已与SDK报告逐字节一致，
见 `environment-materials/comparison.json`；未解决的64个短资源名仍未纳入覆盖。

完整游戏资源激活条件；更广资源、线性/参数化/多节点与组合槽位覆盖；
原版实时相同输入帧与完整第一章。结构对照与恢复对照不等于原版整帧验收。
Apple设备验证按用户要求暂缓，Switch NRO仍需明确指令后才构建。

## Android 实际 EGL 重建验收

最新无游戏资产APK已构建、安装到800×600无窗口模拟器，SD原CPK加载；安装文件
读回哈希相同，未捆绑原Windows DLL、CPK、CSB、BSP或DFF。
正常新游戏播放/跳过两段实际解码视频，逐页推进小木屋对白1至4；未覆盖脚本状态。
之后沿正常对白进入Q01，保留同一进程。N01与Q01分别完成EGL1→2、3→4：
暂停状态、游戏/角色/随机/镜头状态和截图均完全一致。

`DEBUG_STATUS.world_uv`从真实owner读取每材质八槽时钟和两个矩阵的float32位值，
不会推进动画。Q01验收使用`--require-uv`，要求确有绑定而不能以空列表通过。
水面4个、天空2个实际材质的数值状态在引擎重建前后完全一致，随后STEP1使实际
模拟更新数3073→3074；六个材质的时钟都精确增加一次float32的1/60秒。
参见`android-q01-visible-context/verification.json`与`uv-step-verification.json`。

`android-environment-materials-final/verification.json`另确认13对场景元数据在
Android与SDK逐字节一致，且不重启游戏进程。并排和绝对RGB差异图随两次EGL
检查保存。以上不代表Android与PC原版GPU整帧等价，不包含UI迁移或Switch NRO。

首次Q01 EGL2→3检查暂停于切场全黑帧，数值检查有效，但视觉验收作废，保留于
`android-q01-context/visual-acceptance-invalidated.json`。正式结果使用实际场景可见的
`android-q01-visible-context/`，图像已人工复看；验证工具现拒绝统一纯色帧。


后续共享复用：材质列表去重和六层分派已交回既有游戏函数，删除移植侧对应循环，
共享源移入独立目标。新APK再次正常进入可见Q01并完成同PID EGL1→2、六个材质
恢复后单步验证；历史图形门槛不变。详见[世界UV共享分派](WORLD_UV_DISPATCH.md)。
