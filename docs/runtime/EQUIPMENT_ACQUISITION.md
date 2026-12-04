# 装备获取与角色装备的边界

2026-11-08。本轮为 Machine 的真实奖励服务准备同一个装备库存，不新增镜像背包，
不迁移 UI，也不将机关任务调度宣称为完成。

## 原版证据与共享入口

原 EXE `0x4C44A0` 依次查定义、按 TYPE 选七类之一、复制独立 400 字节定义、
分配实例序号、追加该类库存、记录全局装备发现标记，再维护最多六项最近获得列表。
它没有选择角色、写六槽或刷新属性。`GetItemTask::Enter` 的装备分支
（`0x595A80`）直接消费这条获取路径，数量参数固定按一件处理。

`ScriptPlayerEquipment::Add`（`0x5D5200`）是另一层“获得并装备”：它先调用同一
库存获取入口，再分类写入角色六槽并刷新属性。负 player id 提前返回，不是奖励接口。

原有 portable 的 ProcessInventoryCollection 手写了实例序号、发现索引和最近列表。
本轮删除这些重复规则，改为 `EquipmentInventory` 适配器调用已有
`CollectionSlotGroup::ProcessGameData`；原生 PC 的 NativeInventorySession 已使用
同一个共享核心。适配器只管理现代 C++ 的实际实例、深拷贝字段、七类容器和逻辑
存储 token，不含宿主指针，不实现私有 CRT/STL 算法或新增渲染平台依赖。

`PlayerEquipment::Add` 与 `PlayerEquipment::Acquire` 都消费这一个库存 owner。
Acquire 返回实例序号，定义或类型无效返回零；可在角色尚未 Prepared 时获得装备，
不会自动装备、刷新属性或执行装备技能。含技能的装备允许进入库存；原有 Add 的
未绑定技能应用边界仍明确拒绝，不能把“可获得”推导为“技能效果已接通”。

## 原指令对照工具

`tools/portable/equipment_acquisition_oracle` 是测试工具，独立于游戏发行包。
它读取 SHA256 固定的原 PAL4.exe，把 PE 节装入测试进程内存，执行原 4C44A0
指令；只绑定数据库、堆、定义复制、槽追加和全局发现服务。原来的长度、复制指针、
填充和空范围回调指令保持原样。加载时调整本入口的 SEH handler immediate，
测试不覆盖原 CRT 异常展开或 OOM，不能把受控服务边界描述为原版整应用执行。
无 WinMain、原游戏 DLL、窗口、声音或运行中游戏进程的推进。

三条链使用同一输入：原指令、共享 C++ 核心的 x86 真实内存适配、portable 64 位
库存。前两者逐步对比全部状态和关键服务调用顺序；后者对比全部实例的序号、定义、
分类、数值 payload、最近列表和已发现键。真实 CPK 的完整文本/属性由 portable
测试读取并检查独立快照；原 CopyItemSnapshot 的字符串分配器不在本工具验收内。

Windows 原指令工具需 MSVC x86/C++20；CMake 配置时指定 Win32。Linux 测试目标为
`pal4_equipment_inventory_contract`，原有角色/装备回归目标为
`pal4_player_equipment_regression`。`verify.py` 接受已构建二进制，要求新的输出目录。
`--wsl` 模式下 --native 与 --gamedata 使用 WSL 路径，其余使用 Windows 路径。
诊断输入从原 CPK 经 C++ 导出，仅用于对照，游戏不读取它，不是运行时缓存。

最终结果和原指令 provenance 保存在
`H:/PAL4/artifacts/librw-original-targets-20261107/equipment-acquisition-20261108/`。
完成状态以该轮最终审计为准。后续 Machine 的奖励调用应使用 Acquire，不应使用
Add(-1,id) 或给当前主角直接装备；任务必须等待实际提示窗口，不能用独立计时伪造完成。


## 本轮验收结果与剩余边界

原指令/共享 x86/portable 64 位三方对照通过：受控输入 16 步，原 CPK 188 条装备
定义及重复获取共 197 步。关键服务顺序、实例序号/分类/数值 payload、最近六项和
空初始会话下的已获取 ID 集合一致。已有角色装备测试及 Acquire 不改六槽/属性、
未 Prepared 角色可获得、缺失 ID 不创建实例、定义字段独立拥有的回归通过。
可重现结果在 final-cmake-comparison/verdict.json。

Seen 表示当前库存 owner 观察到的已获取 ID 索引，不宣称已接通原 pal4.set 的
跨会话 tree164 发现进度。原 Machine 的 CRC 事件属于 tree116，仍不得塞入
GameDataEntries；这些 settings/发现服务需由共享 owner 接入并单独验收。
本轮未改变渲染代码，不以库存数值测试推导图像、动画、第一章或设备运行验收。


本轮补充构建验收：Linux O2/符号 j6 全量构建与静音/离屏 800×600 主菜单、
新游戏冒烟通过（librw，GL error=0）；Android x86_64 APK 构建通过，未安装运行；
Switch 42 个源文件/43 条生产命令语法通过，无 Switch 应用 ELF/NRO。
最终执行审计：上述证据目录 production-audit.json。图形 117 像素历史门槛继续开放，
本轮不以库存数值通过替代渲染验收。
