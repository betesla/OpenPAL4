# 原始 Clump 的 UV 材质绑定

2026-11-09 修复 `ReadOriginalActor` 的数据丢失：底层 `ReadMaterial` 已解析
0x135 插件的八个动画槽，但角色加载器没有保留到可见 draw，也没有保留隐藏／
未使用材质的槽。现在 `ActorRenderBindings::material_uv_animations` 按实际唯一
材质保存槽名，geometry 的材质引用继续指向同一身份；可见 draw 同步保存其
原材质的槽。相同动画名不代表同一个材质，不能按名称合并。

此元数据是共享不可变源描述，不含 librw、SDK、GL 或平台句柄。旧 P4AR／
合成资源默认缺省，不改变运输格式，也不捏造 UVA。新增元数据有独立16MiB
预算，名称仍受已有流边界和31字符检查限制。它不会自动推进动画或启用当前
受保护的动态资源路径。

## 原包范围

只读工具 `pal4_actor_uv_inventory` 检查了当前原资源中的79个 CPK：
PALActor、palobject、palweapon、ui，以及 PALWorld 下的 CPK。
前三包分别枚举4157、1376、291个有效文件名，没有 `.uva`。
成功通过实际 CRC 索引解析并取得13对 UVA/DFF，来自天空、水面等世界 Clump。
另64个 UVA 名称缺少足以确认的完整路径，显式记录 `resolved=false`，未猜路径、
未当作缺失文件，也未纳入通过数量。本记录不声称全部游戏资源已覆盖。

## SDK、Linux 与 Android 对照

同一验证源分别构建为 Win32 `pal4-actor-uv-material-sdk`、Linux
`pal4_actor_uv_material_contract` 和 Android 的同名结构合同。
SDK 先实际读取原 UVA，激活该字典，再读取原 DFF；随后使用公开 SDK 接口
枚举真实 Clump/geometry/material，观察八槽绑定及真实指针共享关系。
纹理回调仅创建结构占位对象，不绘制图像、不参与生产资源。

SDK 还以真实 SList 和公开 SDK 遍历接口执行未修改的共享
`RwDictSchema::SetClump/CreateClumpList/AddUVAnimToList`，不是另一份去重算法。
跨平台侧验证解析所得材质身份、完整槽名、原 prepend Atomic 访问顺序及其
派生列表，并检查每个可见 draw 仍引用正确的原材质槽。
四段游戏函数6658B0/665910/665930/6659D0的活动IDA完整函数字节与规范
PAL4.exe全同；这不代表已执行原EXE的整个资源生命周期。

13对原始资源在 SDK、Linux、Android 的完整二进制模式 JSON 报告逐字节一致。
测试没有通过移除 CRLF 来放宽比较，而是将两端报告输出统一为明确的 binary
文本序列化。Android 合同作为独立进程运行，当前游戏 PID 保持；不弹窗口。
原有角色回调/冻结材质/资源退休 GPU 合同通过，三张回归图和上轮图像全同，
每对均保留并排及绝对 RGB 差异。

证据目录：
`H:/PAL4/artifacts/librw-original-targets-20261107/actor-uva-lifecycle-20261109/`。
主要文件：`inventory-final/packages.jsonl`、`material-comparison-shared.json`、
`android-materials-current/verification.json`、`game-function-identity.json`。
导出物仅供测试；生产仍从原CPK读取内存成员，不依赖离线缓存或原Windows DLL。

## 不能据此关闭的项目

世界 Clump 已接入逐材质增量播放所有者，旧绝对时间多周期分叉的修复及
60,035点逐位验证见[UV时钟与生命周期](UV_CLOCK_FIDELITY.md)。新增场景解析路径
的13对材质遍历/共享身份/槽位/UV列表也与SDK逐字节一致，证据见
`uv-playback-20261109/environment-materials/comparison.json`。原资源激活条件仍需
独立验收，不给没有UVA的角色包捏造时钟；`RequireStaticActorResources` 和
`ActorResourceFrame` 的保护继续保持。材质结构对照不等于GPU整帧或章节通过。
