# P3：把跨端语义证据用于真实 frame 生成

入口是 tools/mods/native_surface.py 的 `--open-abi --semantic-db <semantic.json>`，后者与 `--clang-report` **不是同一文件**。旧报告修复 tree-sitter 不能独立确定的定义及其插入点；新库只决定额外的 P3 权限。以下从受信任 P2 SDK 增量升级，所有缓存放在工作树之外。

```powershell
# $old = 旧 SDK 目录；$report = 旧 clang.json；$out = 私有新输出目录
# $pc/$android 为两端已配置构建目录；Python 安装 libclang、tree-sitter、tree-sitter-cpp。
python -B tools/mods/weave/semantic_refresh.py --report $report --pc $pc --android $android --jobs 2 --out "$out/clang.json"
python -B tools/mods/native_surface.py --selection "$old/selection.json" --baseline "$old/functions.json" --clang-report "$out/clang.json" --open-abi --semantic-db "$old/semantic.json" --out $out
python -B tools/mods/weave/semantic_frames_test.py
$env:PAL4_SDK_SURFACE = "$out/functions.json"
python -B tools/mods/dev/test_engine_sdk.py
```

- refresh 只解析旧补充报告中源文件哈希改变的条目；诊断、补充身份或遗漏种类变化即失败。它不重建全量语义库。主文件、公共头或工具链改变后，待发布证据应按 [semantic.md](semantic.md) 对当前两端重新提取。旧库中的过期文件不会获得新权限，旧 P3 帧若因此消失会触发 baseline 门禁。
- 每次扩大权限都检查源 SHA-256、ID、签名、精确函数体字节位置、两端实际见证；局部类、宏生成函数体、函数 try 块、歧义及仅单平台见证不升级。缺证据时保留原生成路径，不以未命中的 AST 冒充新能力。新增能力看 functions.json 的 evidence（clang-value / clang-address / clang-lifetime），不是从是否存在符号推断。模板与 constexpr 不自动产生生命周期帧。
- 完整 canonical 值类型且两端一致时，允许已知标量、已登记的无损值记录/枚举与受支持容器；拒绝 uintptr、原生指针、未登记记录、借用 span、vector<bool> 和智能指针。不会把未知 RECORD 当成可复制 JSON；字段 alias 不按短名猜测。
- 只对返回同一个命名参数地址的函数，允许 `T& → T*`。必须是非 const 左值引用、精确相同的算术或标准数组目标类型，所有显式返回必须形如 `return &operand;`。本次调用之外没有可保存的地址；只能返回 `{fromArg: 1}` 这样的受限参数序号。例如 ScriptVector3Operations::Subtract 两个形参同型，但只能返回 operand（1），不能返回 destination（0）。要保留原地减法副作用应调用 original/next 一次，而非直接略过原函数。
- 旧观察帧仅允许由 before/after 扩展成额外可选择受限来源；目标、参数位置、读写性和返回形状不变。新 frame.fingerprint 用于新合同；旧值保留在 compatibleFingerprints，原生查表的可选第 8 列是逗号分隔的旧指纹。旧绑定不能凭此得到新权限。旧 V1 与反射 schema 不改。generator 保留单 ID，不创建影子函数。

## P15：带返回约束的 frame

以 functions.json 的 frame.phases、frame.returnPolicy 及对应指纹为准；这两类均不传递原生地址。无 returnPolicy 仍使用原有 V1/V2 约定。

- **original-only（mode 5）**：没有可证返回来源的指针或左值引用，只有 before / around / after。around 必须传入当前 token 调用一次 modNext(token)（Wasm: pal4_next）或 modFrame(token,{op:"original"})；后者越过下层 around。旧 frame 命令 {op:"next"} 也消耗同一机会。可在调用之前按 SDK 声明调整可写参数，不能写 return、捏造来源、跳过原生实现、重用令牌。旧指纹仍只接受 before / after。**不计为可替换**。
- **presence-or-empty（mode 6）**：仅限两端当前 Clang 定义一致、外层源码存在显式空返回的单参数 std::optional / shared_ptr / unique_ptr 值结果；不覆盖已存在的完整值适配器、不支持自定义释放器。读 result 得到是否存在的 boolean，不是载荷；不干预则保留宿主产生的原对象。写 return 唯一合法值是 JSON false（明确要求空）。replace 可以省略原实现，例：<code>function suppress(t:number):number { modFrame(t,{op:"return",value:false}); return t; }</code>。Wasm 以同一 JSON 请求调用 pal4_frame。不能凭空构造 true，不得把结果用作对象地址或跨帧保存。源码中有空分支不代表调用方在任意时机都允许失败；作者应验证上下文、资源及原函数副作用，尤其是省略工厂调用时。原对象到事务结束才移动或释放。
- 非法写入或无效 continuation 走原桥的失败逻辑，已执行的原生副作用不能回滚或重复执行。构造成功后的 after 和析构之前的 before 不获得新阶段。裸构造/析构、固定长度数组及 GPU 句柄不属于以上空值适配。
- 新增能力后更换当前 SDK 仍需做历史契约检查：缺语义证据而造成旧绑定消失时禁止覆盖。先运行 semantic_frames_test.py、test_surface.py、dev/test_engine_sdk.py；静态通过不代表 native-site 已命中。

## 可选文本返回（G9）

仅 `valueCodec: "pal4.optional-text/1"` 的返回通道。Windows/Android 当前定义均为标准窄字节 `std::optional<std::string_view>`，不处理指针、引用、非标准字符 traits、构造和析构。保留已有 mode 6 空值约束；本投影使用 mode 1 和包含 codec 的独立指纹。读取实参但不可修改；before 只观察，around 用一次 next 或 original，replace 可给出完整结果，after 可改写已返回内容。TS 例（将 handler 绑定到实际目录中的 frame/after）：

~~~ts
function rename(t:number):number {
    const v=modFrame(t,{op:"result"});
    if(v==="OldLabel")modFrame(t,{op:"return",value:"NewLabel"});
    return t;
}
~~~

Wasm 使用同一 JSON，如 `{"op":"return","value":{"hex":"b2e2cad4"}}`。结果为 null（无值）、字符串（UTF-8 原字节；空字符串为有值），或 `{"hex":"..."}`（小写双位十六进制字节；不自动转码）。原始非 UTF-8 用 hex 回读。写入不得含 NUL，最多 16384 字节，仍受帧传输预算；源数据编码由作者核对。未执行原函数时必须显式给出结果。观察或相同内容沿用原 view；改写只在整个调用成功后进入现有稳定池（8192 项 / 4 MiB，跨代保留），拒绝或超额不制造悬空 view；已执行原生函数不重跑。仅返回视图稳定，不保证调用者接受任意业务文本。

## 结果投影

独立的 [frame_values.h](../../../game/core/mods/frame_values.h) 以完整值传输，不扩大旧反射可写字段。valueCodec 参与新帧指纹，TypeScript 入口仍为 dev/engine_sdk.py 的 bindings。以下两个协议的参数只读：

| valueCodec | 结果 | 校验与边界 |
| --- | --- | --- |
| pal4.draw-appearance/1 | 每个 draw 一行：visible、color[4]、uv[2][6]、sort_distance、modulate_material、preserve_native_uv | 仅适用可核实 Mesh 数量的五个 Effect::Appearance；颜色有限且在 [0,1]，UV 有限，两个可选字段保留 null/false 区分；不允许修改行数。 |
| pal4.floor-hit/1 | null 或 {position:[x,y,z], triangle} | FindFloor 与 FindFloorFromAbove，原生三角存储不向 guest 暴露；索引须在本次集合内，高度在查询范围内，位置有限。无效输入直接交原生参数校验。不是对任意几何接触的正确性证明。 |

所有结果继续遵守 JSON 桥的嵌套、工作量与单次请求上限。无法解码、写到一半被拒绝、未返回、返回非法候选时，撤销可回滚的写入并使用原结果或调用一次原函数；原函数已有的引擎副作用不会逆转。真实桥的组合探针见 [semantic_frame_checks.h](../../../game/tests/mods/semantic_frame_checks.h) 的 semantic_frame_checks::run()，单独在没有活动会话的测试进程执行。静态生成或 Python 通过不等于两端原生构建与运行通过。

### 在实际编织目录上复核返回约束

```powershell
python -B tools/mods/weave/verify_return_hooks.py $out --old $old --tests "$vm/pal4_mod_tests.exe"
```

新旧目录各自保留生成的 `functions.json`。脚本核对存活 ID、v1 通道、帧指纹、已有阶段及生命周期。Windows 模式各选一个真实站点传给同一目录编织的 QuickJS 测试，检查必须调用原函数、重复调用拒绝、仅可构造空值及旧观察合约不可越权。每个不同扩展内容使用独立请求 ID；不能绕过宿主的防重放检查。省略 `--tests` 仅核对静态目录，不计为运行时验收。

### G10 · 几何值而非原生对象

仅限按值声明的 `rw::V3d`、`rw::Matrix`，前提是两端同一原文定义、canonical RECORD、起止偏移和原签名均通过已有语义门禁。C++ 另检查实际成员和大小；原生句柄、引用、临时借用、任意别名和未见证站点不由此获得权限。原来已有的 ABI 优先。用生成 SDK 的 `valueCodec` 区分：

* `pal4.vector3/1`：定长 `[x,y,z]`，三项 f32。
* `pal4.affine3/1`：定长 `[right,up,at,pos]`，四个上面的三元组（非展平 16 项，无 flags 或填充位）。例如在 after 中读出 `result`，修改 `m[3][1] += 1`，再以 `{op:"return",value:m}` 返回。需要保留原函数副作用时用 after 或调用一次 original/next，勿直接 replace。

输入槽和 self 只读；不额外开放原生内存。编辑要求有限、各坐标绝对值 ≤ 10⁶；仿射基最大绝对元素 M ≥ 10⁻⁶，|det| > 10⁻⁵ M³，允许镜像和非等比缩放但不允许退化。有效新矩阵清空原生优化标记，使用通用变换。原函数输出未变时保留整个原件（包括 flags 和符号零），不强行规范化原生数据。桥拒绝畸形写入；数值域在帧最终交回原生时检查，非法候选沿用已有原结果或回退调用一次原函数。不会逆转已执行原函数的副作用。结果只在当前同步帧内转换，不建长期池。

### G11 · 按值 RGBA8

仅当 Windows、Android 的 Clang 见证均通过源摘要、完整签名、定义范围、普通自由函数、非 cv 的 RECORD 及精确原生类型检查，且尚无更优先的 v1/v2 返回通道时，按值 `rw::RGBA` 才可新增 `frame.valueCodec = "pal4.rgba8/1"`。编译目标还会检查标准布局、可平凡复制、总大小 4 字节及 red / green / blue / alpha 的无符号字节类型。不会把 RGBAf、别名、引用、地址或 GPU 句柄按 RGBA8 解释。旧通道、旧指纹沿用原有逻辑，不能把旧观察帧升级为可写许可。

- **仅结果**。帧目录保留原参数签名方便检索，参数不可读写；即使形参为数组，运行时也不发布参数槽或 self。四阶段可挂；before 只能观察发生，不可取未产生的结果。around 可调用一次 next 或 original；replace 需要显式 return 或调用 original；after 适合保留原函数副作用。
- TS 与 Wasm 共用 UTF-8 JSON `[red,green,blue,alpha]` 四整数，范围 0…255，不是归一化浮点、packed u32 或 ARGB。Wasm 以 `pal4_frame` 读写；不可发带小数点、指数、布尔值、越界分量或长度不符的数组。无效的组合写入按整帧撤销，即使已写入了前几项；未运行原逻辑则回退执行一次，已执行的副作用不重放。

例如用当前导出的 frame.target、fingerprint 注册 after 处理器：

~~~ts
function tint(token: number): number {
    const c = modFrame<[number, number, number, number]>(token, {op:"result"});
    c[2] = Math.min(c[2] + 12, 255);
    modFrame(token, {op:"return", value:c});
    return token;
}
~~~

具体 ID 和命中须以本次封存目录、签包解析与游戏运行结果为准；只生成 SDK 或通过样本选择器测试不等于开放或实测了任何特定站点。

### 静态标签对 + 角色标识的按值返回（pal4.focus-action/1）

只对 **当前冻结目录中** `frame.valueCodec == "pal4.focus-action/1"` 的站点开放。相同返回值拼写、仅一个平台有定义、引用、指针、生命周期回调都不是准入凭据。当前注册的原生类型为 `pal4::portable::CombatViewAction`。按声明、双端 Clang 规范类型、源码摘要、函数签名和原始边界验证；绑定不按作品名、控制器或函数清单分派。登记新类型须提供自己的静态域、SDK 对应和独立版本指纹，不能自动放行同结构对象。

* V2 帧只开放返回值，不提供 self、任务参数或可写引用；V1 的原有参数和进入/退出站点不变。TS 与 Wasm 使用完全相同的 UTF‑8 JSON 对象 `{kind,stage,target}`。target 是本次战斗角色标识（无符号 32 位整数），不是任务、队列句柄、角色数据库编号或地址。0 表示无目标；战斗聚焦层仅保留当前场上存在的标识。修改的是镜头、HUD 等使用的动作说明，不改指令实际目标、伤害或结算。
* 可用组合：空字符串/空字符串、defend/perform、flee/perform 须 target=0；attack 可用 protect、approach、perform、return；magic 和 item 仅 perform；stunt 可 perform 或 return。空动作允许后续动作源继续匹配。不要用无条件 replace 填充所有空动作；实际动作查询按顺序先取第一个非空说明。
* 例：在已选站点的 after 处理器中只取消仙术行动的特写目标，其余状态保持原样。原生函数仍只执行一次；直接 replace 也可在不执行原体时构造合法值。

~~~ts
function focusAfter(token: number): number {
  const value = modFrame(token, {op:"result"});
  if (value.kind === "magic" && value.target !== 0)
    modFrame(token, {op:"return", value:{kind:"magic", stage:"perform", target:0}});
  return token;
}
~~~

原值未改时保留原生视图及其存储身份；新标签只指向静态表，不保留 JSON、访客或帧内临时字符串。非法标签、非法组合、错类型、额外或缺少字段、越界数值和失败回执经原有帧事务回滚。已执行原体时不重放。未来未知原生标签对保持原值，不把未知字符串自动登记为可合成值。两端正式增量以该次全目录兼容检查为准。

### 普通特效绘制状态 pal4.effect-render-state/1

仅限双端 Clang 证明的按值 `pal4::portable::EffectRenderState` 无参 const 状态查询方法。保留原 V1 站点；V2 不开放 self、场景资源或粒子参数。须以 SDK 返回的 frame target 和 fingerprint 绑定，不能拿 V1 指纹代替。TS 与 Wasm 采用同一个对象，必须精确包含以下七个字段：

* source、destination：整数 0 至 9，依次为零、一、源色、反源色、源 Alpha、反源 Alpha、目标色、反目标色、目标 Alpha、反目标 Alpha。
* blend、depthTest、depthWrite：布尔值。cull：1 不剔除、2 顺时针、3 逆时针。
* particle：只能是字符串 "none"，明确表示不优化、无场景深度且为普通外观。这里没有可创建、转存或跨帧重用的深度句柄。接收粒子输入的绘制函数不适用。

例：在 SDK 生成的 after 模板中取得 observed 后为透明效果启用加法混合，保留深度与剔除策略：

~~~ts
if (observed.blend && observed.destination === 5) {
  const value: EffectStateValue = {...observed, destination: 1};
  frame(token, {op:"return", value});
}
~~~

这是效果绘制状态而非伤害、材质或场景对象。序列效果会委托到底层效果查询，建议只选择需要的层级，避免对同一效果重复叠加。固定少量绘制组合以复用管线，不要逐帧随机切换。直接 replace 可明确返回完整普通状态；around 调用 modNext 后读取 result，或调用 original，不得两次推进。未知原生枚举、非普通粒子外观不能被投影；原体已经执行则保留完整原值。畸形值和失败回执走原事务回滚，不重放已经执行的原体。
