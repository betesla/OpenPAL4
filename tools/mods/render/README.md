# VK 材质模块示例 · atomic-v1

[实时方向光、光追反射与间接光：配置、降级和实测](sun.md) · [同机位对照](paired_frames.md) · [逐帧截图与具体物件的 GPU 命中核验](frame_audit.md)。

如需多个实际离屏纹理、跨包替换全屏 pass、任意有向无环的采样组合，请看 [GPU 后处理图](post-graph.md)。它与下述材质阶段分别调度。

每个目录的 `mod.json` 把公开资源键指向 UTF-8 无 BOM 的 GLSL 源文件。用 S1 工具把它们分别和 `pal4.base` 放进同一配置，签名并解析；不把本机缓存、驱动程序或 SDK 打进包。运行时只向编译器提供已经解析的包 ID、资源键和源码。单测直接读源文件，测试编译契约，不替代签名、场景命中和 GPU 验收。

`shader/forward` 保留给默认程序，`shader/target` 保留给目标槽，其余 `shader/` 下的已解析资源均视为模块，支持分层命名，例如 `shader/demo.rune/mark`。每次从当前锁的 `resources` 枚举，逐项核对获选包、摘要、签名来源、锁摘要及运行代号，不能混用不同版本的回调结果。新增模块无需修改宿主列表。单次组合最多 64 个模块；当前场景接线一次选择一个目标槽。示例 `demo.detail` 提供青鸾峰门的目标，其他包可以另行提供 `shader/target`，若同键冲突则先让 S1 解算器选择一个提供者。

## 整份程序替换

官方的 [默认前向程序](../combat/pal4.base/content/forward.frag) 和 [第三方暮色版](demo.dusk/content/forward.frag) 都提供 `shader/forward`，消费者只取当前配置解析出的提供者。主机 API 为 `ReadForward(owner,key,text)` → `CompileForward(template,{},options)` → `SetDefaultForward(sharedProgram)`。完整默认程序不依赖材质拾取或指定槽，只有需要局部增强时再用相同模板执行 `CompileForward(template,modules,options)`。`GetDefaultForwardStatus()` 的 `generation == requests`、`origin` 和 `key` 证明实际设备管线采用了哪份完整程序；错误候选不能替换上一个可用版本。未挂载 MOD 配置的旧 CLI 仍有原始启动路径，不能当成已加载官方包的证据。

文件首行为 `// @pal4-forward atomic-v1 open` 或 `closed`，后续每行 `// @pass <公开阶段> <输入颜色版本或 -> <输出颜色版本>`，最终 `// @present <颜色版本>`。这些版本共用原始附件，不分配额外颜色图像。`atomic-v1` 当前接受的世界绘制阶段顺序是 opaque、transparent、effects、ui；它负责世界几何体的完整片元接口，不替换独立 UI、粒子和阴影后端。循环、缺输入、额外阶段或版本不兼容会明确报错。`#version 450` 起是完整片元程序（限 256 KiB），需保持顶点输入、两组纹理绑定、80–124 字节常量字段、特化布尔 ID 0 和单颜色输出与公开样例匹配。

`open` 版本的 `// PAL4_MOD_TYPES` 在输入声明前插入模块函数，`// PAL4_MOD_LIGHTING` 在 alpha 和拾取处理后、雾之前插入调用。保留 `pal4_base`、`pal4_light`、`uv`、`state.has_lightmap` 和 `out_color` 对应接口。选择 `closed` 可自由编写整段符合布局的 GLSL，但组合其他有效模块会明确报错，不能宣称同时生效。

## 局部模块

| 包 | 资源键 | 贡献 | 缺能力时 |
|---|---|---|---|
| demo.detail | shader/detail | 按纹理导数过滤细节和局部遮蔽 | 缺 derivatives 时跳过 |
| demo.wet | shader/wet | 调低粗糙度、压暗漫反射；细节存在时排在其后 | 缺 fragment 时跳过 |
| demo.lighting | shader/lighting | 用烘焙照度、金属度和粗糙度近似漫反射和镜面响应，独占替换默认光照 | 缺 lightmap 能力时用默认模型 |
| demo.grade | shader/grade | 材质内调色，不改变 UI、天空或其他物件的绘制顺序 | fragment 是必要能力；不支持则拒绝这组改动 |
| demo.rune | shader/demo.rune/mark | 给目标材质叠加青色十字线索 | 缺 derivatives 时用同图案硬边版 |
| demo.rune | shader/demo.rune/rim | 给同一图案添加发光边缘 | 缺 derivatives 时跳过 |

### 验证线索降级

在原四包配置中另启用 `demo.rune`。正常能力有 6 个模块；设置 `PAL4_VK_MOD_CAPS=fragment` 后剩下湿润、调色与硬边十字。查看 `order`、`disabled` 和目标槽的 `composedShader`，再对照拾取覆盖区和合成图；仅发现包或 SPIR-V 编译通过，不能证明玩家看得到线索。这个样例验证同一物件的材质提示，不代表已走完原作剧情或解谜。环境掩码只能移除能力，不能给设备增添不支持的功能。

## 新写一个模块

首行字段区分大小写，列表逗号分隔、内部不加空格，单个模块不超过 64 KiB。函数名由宿主按组合次序重命名；辅助函数使用 `private=cue,helper` 声明后仅在本模块内生效，未声明的全局符号应加作者前缀。模块不接受预处理指令、include 和 NUL。

```glsl
// @pal4 stage=surface reads=baseColor,roughness writes=baseColor,roughness after=shader/detail capability=fragment required=false
void modify(inout Surface s, Parameters p) {
    s.baseColor *= 1.0 - 0.25 * p.wetness;
    s.roughness = mix(s.roughness, 0.12, p.wetness);
}
```

- `capability=fragment,derivatives` 表示两者都需要。所有局部模块隐含要求 fragment。`required=true` 缺能力则拒绝整个局部组合，不影响独立的基础程序。可选模块可另起一行写 `// @fallback capability=fragment`，以下给出共享声明和参数的第二个完整实现；两种实现只编译其一，保留错误行号。若两者都不可用，记录原因并跳过该模块。参考 [mark.glsl](demo.rune/shaders/mark.glsl)。
- 顺序是 `surface → lighting → grade`，同阶段没有约束时按资源键确定；`before=`、`after=` 只对存在的模块生效。环、重复键或跨阶段反向约束都会报错。有多个 lighting 时必须用 `Options.lighting` 指定其中一个资源键；显式选择的可选模型不可用时退回当前基础光照，不擅自启用被替换的另一模型。
- `Surface` 有 `vec3 baseColor, lightmap, emission`，`vec2 uv`，`float roughness, metallic, ao`。`uv` 和 `lightmap` 只读；每个模块获得一份当前值，只有 `writes` 声明的字段复制给后继；`grade` 只能写 `baseColor`。没有替换光照时执行 `baseColor * lightmap * ao + emission`。`reads` 是作者声明，不是沙箱；只有可信来源的着色器才应进入驱动。
- `Parameters.detail/wetness/grade` 范围均为 0–1，动态更新使用现有 push constant 中的三个 UNORM8 通道。光照图标志和增强标志独立，未命中的槽仍使用原管线；诊断拾取走原始深度与 alpha 规则，不经过材质模块。
- 编译错误使用 `包 ID/资源键.glsl:行号` 定位；快照只在命中槽记录真实 `mod://包 ID/资源键` 链。新增绑定、改变插值变量、push constant 布局或特化常量不属于此 ABI，SPIRV-Tools 验证与布局检查会拒绝不匹配的程序。源码编译发生在目标机进程内，未调用外部 glslc。
- 本层只替换既有的前向片元阶段，无世界空间法线时不宣称实现物理准确的 PBR；细节遮蔽不是屏幕空间 SSAO。图调度器可检验深度/法线、估计、模糊、合成、屏显的依赖、屏障、裁枝、临时槽复用，但 `StageMaterial` 不会把未实现的额外图节点当成已执行。

## 接入与诊断

1. 资源入口使用 `ReadModule(owner, key, text)`，一次组合多个模块。`Options.cache` 指向私有缓存目录；设置 `Options.target` 区分目标格式、采样数、接口及渲染模板。`CompileForward` 即使没有模块也编译完整默认程序，若 `order` 为空无需重复挂载局部程序。单测使用的无包 `Compile` 在没有生效模块时 `words` 为空；调用 `UndoMaterial()` 返回当前默认程序，不把这种回退计作动态编译成功。
2. 在场景创建前启用场景检查，取得 `SceneMaterial.slot`。在完整视图族之外调用 `StageMaterial(slot, shared_ptr<const Program>, parameters)`。`GetMaterialStatus().requested` 是请求代号；只有首个非拾取、非阴影目标 draw 成功创建管线后 `generation` 才等于该代号。`pending` 代表尚未命中，`error` 代表错误，`hits` 统计这一代的匹配提交次数而非像素数。管线组只在成功时替换，引用它的 GPU 帧槽完成后才可销毁。
3. `UpdateMaterial` 只改参数；检查 `installs` 不增加。`UndoMaterial` 撤下动态程序，不改变同一槽上独立的贴图或颜色补丁。语法、布局或调度错误发生在入队前，旧版继续运行。
4. 缓存以编译器版本、目标和完整源码请求确定身份；文件名只是短索引。读取时再次比对请求、长度、校验值和 SPIR-V 布局。`cacheRecovered` 表示旧条目损坏后重新编译，`cacheHit` 且 `compileMs=0` 才是暖缓存。不可写缓存目录不阻止有效程序运行。它不是设备专有的 `VkPipelineCache`。
5. 开发目标 `pal4_mod_render_tests <本目录> <私有测试缓存>` 或 CTest `pal4_mod_render_contract` 验证这些 CPU 与本机编译器契约；`test_peak_bytes` 是整个测试进程峰值，不是游戏占用。SurfaceHost 设置 `PAL4_VK_GPU_TIMING=1` 可按主场景命令缓冲首尾时间戳读取最近完成的 WSI 帧；只有 `sceneValid` 为真才报告 `sceneMs`，不包含独立离屏提交，未支持时不得用 CPU 时间冒充。

## 签名的世界级阶段组合

原有 `shader/target` 的单材质行为不变。需要将已启用的签名阶段应用到整个前向世界时，
可由任一已选包提供资源键 `render/selection`，内容为：

```json
{"scope":"global","lighting":"shader/lighting"}
```

`scope` 可为 `global` 或 `slot`（默认）；`lighting` 可省略，多个 lighting 候选时
必须明确选其中一个资源键。`slot` 仍须提供已签名 `shader/target`；未知字段、未知
作用域或无效键拒绝整组。组合使用已选锁、包签名和内容代次；必需能力不可用拒绝
整组并保留已签名基础程序，可选阶段按既有 fallback/跳过规则降级并输出原因。不存在
`render/selection` 的旧包继续沿用单槽语义；既无 target 也无 selection 不会暗中改变
整张地图。后处理图仍独立调度，不受前向材质 scope 影响。

当前构造时读取并发布快照，**不是热重载**。运行中的候选预检仅对渲染资源的选择或实际签名内容变化返回 `render.restart`；
其他锁或代次变化不会因渲染被误报。需宿主在安全边界呈现诊断并重建会话。`Diagnostic()` 提供阶段或后处理拒绝原因；
真实 GPU 管线状态仍需读取各自安装状态，成功编译不等于画面命中。

先运行 `pal4_mod_render_contract` 检查旧样例、阶段、能力与冲突，再跑下述签名场景。
程序来源和像素对照要分别检查；这里的通过不代表支持任意 Vulkan 管线或实时重建。

### 签名全局组合验收

`global_fixture.py` 从 `--source` 指定的构建输出仅拷贝并信任已有 `pal4.base`，
另外用调用者的独立测试密钥构建签名的阶段、替代 lighting、全局 selection 和必需能力
夹具。仅准备签名包（不启动游戏）：

```powershell
python -B tools/mods/render/global_fixture.py --source $official --host $hostExe --key $privateKey --output $newOutput
```

追加 `--exe $vkExe --data $originalData` 才运行隐藏 Q01 实测；脚本每次选择测试前先
枚举显示器，分别核对冷/重开全局像素差、实际已安装程序 key、选择的 lighting、
可选能力降级和必需能力不足时拒绝，并将数据写入新目录 `evidence.json`。
ReviewScene 在发布本测试自己的 base 程序**之前**先创建实际 RenderSession、绘制并
核对其安装 key，再捕获基线，避免测试自身覆盖实际选择造成假阳性。运行中的候选
更换 `shader/*`、`render/pass/*` 或 `render/selection` 的所有者、签名或内容时报
`render.restart`；其他非渲染变更仍按各自的章节规则处理。

P3 Windows VK 实测 Q01：在 800×600 主视图，默认能力改变 479,996 个像素，
低能力改变 479,592 个；同一配置冷启动与重开摘要相同。未设置全局阶段激活位时
即使 Vulkan 安装的 key 与预期一致，像素差也会是 0；因此检查两者。动态材质槽使用
独立参数，空阶段的基础包仍保留原版 push constants。必需能力缺失的负例为
`module.required`。不代表 Android 真机 GPU 的性能。
