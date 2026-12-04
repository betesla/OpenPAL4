# HAnim 正弦兼容边界与严格回调验证

2026-11-08。本次消除了此前受控 1800 样本的 180 个四元数分量差异。
这是有限数学边界的修正，不代表任意动画、章节主循环或原版整帧已通过。

## 原因与实现来源

对同一组顶层四元数输入，公开 `RtQuatSetupSlerpCache` 返回的角度字与现有 licensed
acos 全部一致；在零/半点积附近，sine 相关缩放系数却不同。此前将系统 double sin
的结果缩窄为 float，不能等价于原版使用的 reduced-sine 多项式。旧实现对已测试
真实动画相符，只说明当时样本没有暴露此处差异。

`rw_math::HAnimSin` 采用独立开源 newlib/fdlibm `kf_sin.c` 的零尾项核心，保留原许可，
源码和哈希见 [fdlibm README](../../game/third_party/fdlibm/README.md)。未转录 SDK 私有
实现，没有依赖其 DLL、引擎或平台指针。SDK 的公开缓存/回调仅用于独立取值对照。

函数仅用于 HAnim 最短弧插值的角度/权重计算，不是通用 sin，不做范围缩减；
不改变 Frame 的轴角变换。按源多项式使用 binary32 中间值，禁止 fast-math 和
乘加融合。sqrt/acos、倒数系数、点积及半球选择继续复用既有实现。tiny/signed-zero
也执行核心多项式，未采用 newlib 的 IEEE 异常生成短路；此边界与公开宏输出对照。

## 验证范围

`pal4_hanim_quaternion_contract` 现在除四元数外，还比较插值平移三分量及实际
apply 回调生成的全部 16 个矩阵字（包括 flags/padding）；没有只检查最终图像。
`require-quaternion-exact` 对上述任一差异均返回失败。旧报告仍保留，不改写历史。

| 同源公开 SDK 对照 | 本轮结果 |
| --- | --- |
| 原受控 1800 样本 | 四元数、平移、完整矩阵字全同 |
| 原实际 GOB 1885 样本 | 四元数、平移、完整矩阵字全同 |
| 新增 20968 样本 | 四元数、平移、完整矩阵字全同 |
| C01/C02 双向混合 5586 记录 | 所有姿态、矩阵及元数据字段全同 |
| 共享 ActorPlayback 698 次实际矩阵更新 | 92834 节点、1114008 矩阵分量和时间字全同 |
| 真实 SceneObjects 原版世界对照 | 14381 条关联/顺序、120/301 队列、126 主角 ID 全同 |

新增样本由 `generate_hanim_quaternion_cases.py` 生成：固定种子 611081，20000 对
随机单位四元数，另有 968 个零/半点积、near-linear 阈值邻居、正负半球、四个轴及
端点/邻近端点输入。共 24653 个回调样本，比较 98612 个四元数分量、73959 个平移
分量和 394448 个矩阵字。全覆盖或任意输入等价不由这些有限测试推出。

生成器产物只供诊断：正式游戏仍由 C++ 读取原 CPK 并在内存中解析。

```text
python generate_hanim_quaternion_cases.py NEW-input.bin
pal4_hanim_sdk_oracle NEW-input.bin NEW-sdk.bin
pal4_hanim_quaternion_contract NEW-input.bin NEW-sdk.bin NEW-report.json require-quaternion-exact
```

SDK oracle 只在 Windows 验证环境执行，窗口按已有静音、隐藏 800×600 测试规则创建。
跨平台产品不链接它。GPU 检查串行执行，无原进程新输入或帧额度。

证据根目录：`H:/PAL4/artifacts/librw-original-targets-20261107/`。
关键文件：`hanim-sine-full-*-comparison.json`、`hanim-sine-events-comparison.json`、
`hanim-sine-blend-comparison.json`、`hanim-sine-world-original-comparison.json`。
后续整合状态和源文件哈希以 `hanim-reduced-sine-production-audit.json` 为准。

最终整合：23 项 GL3 回归、256 次有实际成员关联的入场/退场、待入场移除、
原 DFF 及晚期失败清理、Linux/WSL 菜单和新游戏 smoke 通过。真实 SceneObjects
局部图与另外五张原生回归图逐字节一致，各有绝对 RGB 差异图，不配准。
Android x86_64 APK 编译通过，当前 ADB 设备/mDNS 均为空，未安装或运行；
Switch 31 个源文件的 32 条生产者编译命令仅语法检查通过，未生成 ELF/NRO。
这些主机构建和离线检查不能替代 ARM64、实际 Switch 或 Apple 设备验证。

章节工厂、完整 ScenePass/序列资源、Machine/角色接线、EGL 生命周期和第一章验收
仍按 [SceneObjects 资源事件](SCENE_OBJECT_RESOURCE_EVENTS.md) 继续。Apple 验证暂缓。
