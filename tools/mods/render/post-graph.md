# VK 全屏后处理图

在启用了 MOD 渲染编译器的 PC 和 Android VK 版中，`RenderSession` 从当前锁读取 `render/pass/<id>`，核对作者、包、摘要、锁和代次。每个获选资源提供一个 UTF-8 GLSL 文件，不接收本机文件路径、驱动二进制或原生 GPU 地址。未安装任何 pass 时沿用原帧，不复制图像。图在创建会话时编译；不轮询开发目录。

## 已声明 pass 的热更

保持原签名作者、提供包、资源键集合和路径。可同时编辑多份 GLSL（包括输入/输出、顺序和参数），编译器始终处理同一候选锁解析出的完整选中图。PC 编辑器：`project.check` 构建、签名并报告影响，`reload.plan` 在游戏线程试编译后丢弃，不改当前图；`reload.apply` 或 `runtime.iterate` 在安全点重新验证并随代次一次发布。解析、排序、shaderc 或 SPIR-V 失败返回 `render.post.rejected`，保留原锁、代次和画面。成功后须 `runtime.step` 再 `visual.inspect`，检查新帧而非上一张截图。锁变化但 pass 字节未变，不重编。未获选的文件不产生可见效果。新增/移除 pass、换提供者、改 shader/forward 等仍需重建；无渲染器的桥接进程不能确认热更。

Android 仅支持[显式授权的调试预览](../dev/visual.md)，只传同一纯后处理扩展的已签包。两端均以设备创建图形资源前的 CPU 校验作为提交边界：设备分配或图形管线失败仍按下文保留原图，**锁更新不证明已成功绘制**。

## 写一个 pass

```glsl
// @pass reads=scene writes=display params=0.85,1.0,0.92,0
vec4 effect(vec2 uv) {
    vec4 pixel = texture(source0, uv);
    return vec4(pixel.rgb * params.rgb, pixel.a);
}
```

将它放在包里，声明 `"resources":{"render/pass/my.tint":"shaders/tint.glsl"}`。通过既有工具签名、启用并解析。每个 pass 恰好写一个颜色版本；输入是按顺序绑定的 1–4 个不同版本。版本和 pass 名由 1–96 个小写 ASCII 字母、数字、点、下划线、短横线组成，不能含连续两点。首行字段用空格分开，列表用逗号分开，不加空格：

- `reads=scene,halo` 对应 `sampler2D source0`、`source1`，以此类推。用归一化坐标采样，最近点、边缘钳制。只读的 `scene` 是当前已解析主色图（包括 UI），不是深度、阴影或历史帧。
- `writes=halo` 产生中间图像，`format=rgba8`（默认）或 `format=rgba16f`；`writes=display` 直接写交换链，按交换链格式输出，不可作为输入。图必须有且只有一个 display 写者。格式、采样、尺寸和内存由宿主管理。
- 输入决定数据依赖；可用 `before=x,y` 和 `after=z` 指定额外执行顺序。先检查整图，再执行 display 所依赖的部分。多写者、缺依赖、环、重复读、同图反馈均拒绝。同名 pass 只能通过锁的资源选择替换，不可按加载顺序抢占。
- `vec2 extent` 为目标像素尺寸，`vec2 texel` 为其倒数，`vec4 params` 来自可选的四个有限浮点数（绝对值不超过 65504，缺省全零）。32 字节片元推送常量，描述符和入口由宿主生成。代码只提供一个函数；不开放预处理、全局变量、循环、数组、discard、直接取未检查整数坐标、额外布局和存储写。使用 shaderc 编译并经 SPIRV-Tools 校验。

## 实例与失败处理

[demo.bloom](demo.bloom/mod.json) 的 highlights → horizontal → vertical → composite 产生三个逻辑中间版本。bright 在 horizontal 后就不再读取，因而 vertical 的 halo 可以复用其分配。最后同时读取 scene 和 halo。加入 [demo.halation](demo.halation/mod.json)，在 profile 的 resources 中设置 `"render/pass/composite":"demo.halation"`，只替换最后一步。卸载替换包并移除该选择即可还原。若要接入更多中间图，新增 pass 并替换合成器读取新版本。

主色附件完成后、捕获及呈现前，GPU 将 scene 转入 RGBA8 采样图；随后每个 pass 用独立管线、描述符集和全屏三角形绘制，颜色写入和后续读取间有显式屏障。只对主交换链执行，不递归处理离屏目标。每图最多 16 个文件，每个 16 KiB，每个执行的片元程序最多 32 条静态采样指令，最多 8 个中间槽，图像设备分配共限 256 MiB（含 scene）。不开放任意几何、计算着色器或无约束显存访问。

解析、编译失败不发布候选；GPU 不支持相应格式、内存超限或管线创建失败时，不记录部分候选，继续使用已有可用图或未处理主帧。提交新图前先准备资源；替换时等待旧提交释放，交换链重建时重新分配。PC stderr 和 Android 的 PAL4Mods 日志中查找 `render.post`，首帧记录 pass 数、槽数、分配字节和提供者；日志只是录制证据，不能代替像素对照。

## 验证

1. `pal4_mod_render_tests tools/mods/render <独立缓存目录>`：编译两个样例，核对资源生命周期、排序、替换、错误拒绝及撤销；不依赖设备。
2. 分别准备已签名且锁定的 `<sets>/bloom` 和 `<sets>/halation`（上述配置搭配相同 pal4.base）。PC 私有 Q01 隐藏窗口：`python tools/mods/render/verify.py --exe <VK程序> --data <gamedata> --sets <sets> --output <新目录> --profiles bloom halation`。每次启动前重新枚举 4K 显示器。核对冷启动和重启的 `review.json.post`、基线、处理、重复、撤销四张 BMP。两个样例应有相同基线、不同处理结果；各自重复帧相同且撤销后恢复。
3. Android 可先用[独立 Vulkan 探针](../../../game/tests/mods/post_probe/README.md)验证两套图、错误回退、停用和像素读回。真机章节另需在带 shaderc 的实际设备分别启用、替换、禁用，观察相同关卡、旋转或重建交换链并核对日志和截图。PC 和离屏测试不代替真机验收。
