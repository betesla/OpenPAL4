# 原版世界材质过滤准备

2026-11-07。共享场景资源在创建GPU纹理之前应用原版GameWorld材质过滤准备；
不在GL后端统一覆盖所有贴图。当前消费者为原始CPK的BSP世界及已接入的
trans/clip/clipNA/sky环境层。水层的参数槽被读取，但本项没有新增水层消费者。
UI世界/CEGUI、角色、特效的既有资源准备不在本项改动范围内。

## 真源及缺失步骤

当前IDA输入launch.exe SHA256为
`9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3`。
原始Q01抓帧JSON SHA256为
`4b9ca6d374aa894d476513875b9811a18d786ac4e8e5656db9fb18211a2e4dd0`。
其800×600主帧295个FVF594/PS世界提交，第0阶段min/mag为LINEAR、mip为NONE；
第1阶段光照贴图仍为线性mip过滤。不能用第0阶段规则覆盖第1阶段。

- 0x660590构造函数将word10/17/22/27/32/41初始化为1。
- 0x661700从world.flr依次读取这六个DWORD；流不存在则保留构造值。
- 0x6656F0将参数0..5转换为RW模式1..6，再遍历材质。
- 0x6656D0仅对材质的实际texture引用写入+80处过滤字节，空引用不写。

本轮在活动IDA复核输入身份、汇编及现有共享C++；没有重写这些游戏规则。
GameWorldObject::InitializeMaterialModes及kMaterialModeWords提取原构造赋值与字段表，
由原构造、GameWorldMaterialParams::Load和移植适配共用。原三项共享测试继续通过。

当前原包Q01/Q01和Q01/N01读取路径均没有world.flr，因此使用原版默认参数1，
转换为RW LINEAR。此前移植端没有执行这一步，保留Texture的三线性默认值。
Q01的33份漫反射贴图和环境层现为线性过滤，7份独立光照贴图保留原有三线性；
N01为12份漫反射及2份独立光照贴图。数值来自实际CPK消费者测试。

## 分层及模式

world_material_filtering是无GL/SDL/librw头依赖的资源适配模块。
ReadWorldMaterialModes在原包内存成员上调用共享GameWorldMaterialParams::Load；
PrepareWorldTextureFiltering以实际Scene.draws/Texture引用提供逻辑视图，复用
RwMaterialFlags::SetWorld/SetMaterial。地址只在局部适配器中解析为实际纹理索引，
不截断真实指针、不分配虚假资源，不改变几何和draw顺序。同模式重复材质引用的写入
是幂等的；若纹理同时被漫反射与光照贴图两种用途引用，保留同一对象身份。

| world.flr参数 | RW过滤值 | 空间过滤 | mip过滤 |
| --- | --- | --- | --- |
| 0 | NEAREST / 1 | nearest | 无 |
| 1 | LINEAR / 2 | linear | 无 |
| 2 | MIPNEAREST / 3 | nearest | nearest |
| 3 | MIPLINEAR / 4 | linear | nearest |
| 4 | LINEARMIPNEAREST / 5 | nearest | linear |
| 5 | LINEARMIPLINEAR / 6 | linear | linear |

RW第4/5模式的名称不能直接按字面猜测；映射已核对librw实际GL/D3D转换表。
portable::TextureFilter保留旧linear=0/trilinear=1值，补充其余四种采样组合。
librw创建/持有纹理、生成所需mip链并设置采样状态；兼容GLES路径消费同一过滤数据。
光照贴图专用引用不由世界漫反射遍历修改。大于5的参数沿共享原规则不覆盖原属性。
短FLR在移植读取边界拒绝；这不是原版损坏文件处理的等价验收。

## 验证及基线

证据目录：H:/PAL4/artifacts/librw-world-filter-20261107/。

- shared-tests.json：原世界构造、参数读取、材质回调三项共享测试。
- filter-cpu.log：缺失文件默认值、六模式、空/重复/共享纹理、独立光照贴图及输入校验。
- original-materials.json：Q01/N01真实CPK世界与环境消费者。
- filter-gpu.log：六种模式实际到达GL采样器，min/mag及mip存储符合预期。
- validation-final/validation.json：17项渲染合同（含新增过滤器）；linux-smoke-final为真实菜单/新游戏。
- HOST的ES3.1/ES3.0/无各向异性扩展、上下文销毁恢复、怪物及alpha合同均复测。
- Android原生库/ARM64模块/资源模块测试及公共头门槛编译通过。

旧三线性输入的历史golden完整保留。本轮独立原版状态与同帧画面确认修复后，另存
linear-world-regression-baseline及manifest，不将新快照描述为原版逐像素通过。
该回归快照保留上游历史alpha输入，生产GREATER/ref0另存q01-original-alpha，
两者不混用。SDL/HOST生产状态的环境/人物两图逐字节一致。

固定原版相机、姿态和时间、800×600、不配准的全帧RGB MAE：
修复前4.7967076389，修复后1.6097159722，减少66.4%。
original-before/after/filter-change各保存并排及绝对RGB差异图。原版视觉验收仍为false；
阴影/剩余3D消费者、完整第一章/战斗及平台实机行为尚未因此完成。
没有生成/部署APK或Switch应用ELF/NRO；Switch仅进行源文件纯语法检查。

新增过滤器已纳入标准runner，最终17项均通过；独立版本基线复验记录为integrated-validation.json。
Switch本轮14个受影响源文件通过纯语法检查，未生成对象或应用ELF/NRO。
