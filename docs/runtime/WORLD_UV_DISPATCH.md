# 世界UV更新复用共享游戏分派

2026-11-09。生产UV状态、原字典读取与EGL恢复见
[UV时钟与生命周期](UV_CLOCK_FIDELITY.md)。本次收敛此前新增所有者中仍自行实现的
材质列表去重和六层更新循环；不修改UI，不增加SDK私有算法。

## 实际调用与所有权

`BuildUvMaterialList`按原解析器保留的真实材质访问顺序，将每次访问交给现有共享
`RwDictSchema::AddUVAnimToList`。适配器只提供材质是否绑定动画、列表存储/追加/
读写等服务；别名、多次访问、八槽名称仍来自原资源。删除原来的`vector<bool>`去重。
返回值为源材质ID；对库的有界handle转换不改变身份或访问顺序。

流读取和Atomic遍历已由原资源loader完成，列表适配器不伪造Clump/Atomic，也不
重复遍历算法。未绑定的流、销毁、渲染和更新操作均明确拒绝，不能作为空成功服务。

`WorldUvAnimations`拥有实际世界UV资源的`GameWorldObjectState`字段：六组字典/
列表/时间比例及ready word12。每组Layer拥有对应的原字节、材质表、真实librw对象
和列表存储；这些字段是其更新操作数，不另保留第二份`RwDictSchema`成员。
全部加载成功后才置ready；退休置零，完整恢复成功后才恢复ready。

`ReadyForRender()` now exposes this existing word read-only, checks that it
agrees with suspension, and rejects reads during a failed or active update.
The partial chapter world-frame runtime uses it for the original world-render
gate; the remaining 519C50 manager phases and active frame integration are
still required. The Q01 renderer contract checks loaded, suspended and resumed
readiness against the original CPK-backed owner.

每次显式模拟更新先验证步长，再调用现有共享
`GameWorldRenderer::UpdateRenderParameters`。六组offset和更新顺序由该游戏函数
决定，适配器将每次回调交给对应Layer的共享`RwDictSchema::Update`和librw公开接口。
绘制、只读报告和恢复不推进时间。该接线不代表整个原GameWorld及全部激活条件已接通。

`pal4_portable_uv_schema_game`独立编译两份既有游戏源文件。`rw_dict_schema.cpp`
已从arena的直接源文件列表移出，arena和UV组件链接同一目标，避免反向依赖arena
及单个链接图内重复编译。上层公共接口不引入平台渲染API。

## 原版证据

活动IDA的0x661890全部88字节与规范PAL4.exe函数体完全相同：先检查+48，随后
按+28/+56/+76/+96/+116/+136调用原字典更新，原float位值不变。
规范EXE SHA256为`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`。
没有改原EXE、原进程或库归属清单。

证据目录：`H:/PAL4/artifacts/librw-original-targets-20261107/world-uv-dispatch-20261109/`。
`game-function-identity.json`保留地址、字节数和哈希。函数体核验不替代实际整帧/剧情验收。

## 验证范围

- 复用现有`game_world_renderer_tests.cpp`：ready门槛、六个offset、原delta位值和顺序。
- 13对实际UVA/DFF通过实际新列表适配器，报告与已有独立SDK遍历/共享回调输出逐字节一致。
- NULL UV测试；实际Q01 CPK的生产owner/GPU只读与恢复、恢复后下一更新一致。
- 历史环境图零差；角色与组合图仍各117像素差异，合同仍以非零退出，未放宽门槛。
- Switch八份真实生产命令仅`-fsyntax-only`通过；没有生成ELF/NRO或真机性能结论。

Android最终运行、图像差异、二进制与接口审计以本次证据目录的最终报告为准。
之前60,035点SDK逐位时钟验证仍保留，未将共享分派接线扩大为全部资源覆盖。
阴影BOX、原版整帧、真实LocalFloat消费者、完整怪物入场、第一章及Apple验证继续开放。


## 最终Android及分层验收

最新x86_64 APK实际安装/读回哈希一致，无原Windows DLL或游戏资产捆绑；ELF
动态依赖只含Android/系统/开放库。通过正常新游戏至可见Q01，同PID EGL1→2
恢复前后RGB全同，实际六个材质的UV状态全同；STEP1使模拟更新2736→2737，
六个时钟全部精确增加一次float32的1/60秒。

新列表适配器的13对Android报告也与SDK逐字节一致；执行时没有重启游戏进程。
公共渲染头的既有负向类型/头依赖检查通过。最终结果分别见本次证据目录的
`android-q01-visible-context/verification.json`、`uv-step-verification.json`、
`android-materials/verification.json`、`android-dependencies.json`和`production-audit.json`。
Linux五张资源/恢复图与本次改动前逐字节一致，全部附并排和绝对RGB差异图。
模拟器为800×600、无窗口、无音频；没有抢焦点或向原版参考进程发输入。

该检查仍不等于原EXE整帧通过，也不证明全部世界/角色激活时序、所有资源或第一章。
