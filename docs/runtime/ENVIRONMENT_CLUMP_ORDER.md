# 原环境 Clump 边界与队列差异（2026-11-07）

本文记录迁移前的分叉定位和独立 GPU 诊断。后续原生环境 Clump、共享队列及 water
已接入生产路径，当前状态见 [原生环境渲染](NATIVE_ENVIRONMENT_RENDERING.md)。
下文展开诊断及其误差/代价是历史证据，不能当作当前实现或完整画面验收。

## 原版依据

活动 IDA 输入 SHA256 与规范 `I:/Games/original/PAL4.exe` 相同。
`environment-sort-ida.json` 保存以下函数字节及指令，并逐字节与规范 EXE 比较通过：

- 65FCF0：以实际 Atomic 球心变换到世界空间，再计算到当前相机的距离平方。
  它不是相机前向点积。
- 660100：对队列距离使用严格大于比较。
- 660120：原游戏的排序/回调/清空队列流程；原队列不是稳定排序契约。

现有共享 `RwGeometryPlugin` 已恢复这些游戏函数。后续应复用共享队列，不能再
写一个“看起来相近”的排序器或仅用 stable_sort 宣称队列等价。RW 数学、流读取、
索引缓冲与 GPU 提交继续由已验证兼容接口及 librw 负责。

原 51A1C0 的场景尾部依次提交 secondary Clump、arena sequence、primary Clump，
最后排空三个原队列。共享 `BindGameArenaRenderClumps` 对 arena+52/+72/+92 接入
队列，+52/+72 再接距离回调。原 `game_world_initializer.cpp` 明确加载 water DFF/UVA。
这些事实不能用当前移植侧“world→全部环境→角色”的顺序替代。

## 原版实际对象观测

PID71872 的 request6 零帧额度回执确认仍 held，completed/granted 均为1，未推进
原版游戏。`read_environment_clumps.py` 只读既有 singleton，不调用 lazy getter，
按匹配 SDK 的链表布局读取并重复核对全部字节，结果在：
`H:/PAL4/artifacts/librw-original-targets-20261107/original/environment-clumps-held6.json`。

| 原层 | 原 Atomic 数 | 8449 队列启用数 | 实际回调 |
| --- | ---: | ---: | --- |
| trans | 0 | 0 | 无 |
| clip | 3646 | 3646 | 663470 距离回调 |
| clipNA | 100 | 100 | 65FAB0 入队回调 |
| water | 18 | 0 | 77F7E0 原默认回调 |
| sky | 3 | 0 | 77F7E0 原默认回调 |

clip 的两个多材质 Atomic 使展开诊断出现3648个draw；draw数不能当Atomic数。
原 water 18个对象实际存在，而当前 ArenaSource 的环境发现列表及合法 kind 没有
water。这是独立的生产接线缺口，不能因为当前章节已有画面就认为环境已完整。
原版材料/纹理名也随观测保存，后续应与原 CPK 公共 Clump 读取结果对应。

## 串行 GPU 隔离结果

原始参考仍为 `original/compare-original-draws-71872-2.bmp`，800×600，无配准。
同一 O2/带符号探针、同一原 CPK/相机/姿态输入串行运行三种模式：

| 模式 | RGB MAE，0–255 | clip资源数 | 作用范围 |
| --- | ---: | ---: | --- |
| 当前生产默认 | 1.3633958333333334 | 18 | 原有按材质合并路径 |
| 保留原 Atomic、仍用视深排序 | 0.7533027777777778 | 3648 | 仅诊断 |
| 保留原 Atomic、距离平方排序 | 0.74428125 | 3648 | 仅诊断 |

主要改进来自消除跨 Atomic 的材质合并；径向键有进一步改进，不能把全部差异
归因于距离公式。更早的单独改键试验因生产环境不保留 atomic_centers 而没有实际
改序，输出逐字节未变；它不证明原版距离键没有作用。

`environment-order-final/runs.json` 记录命令/退出码及每次输入哈希，默认模式输出
与前轮 DDS 生产基线逐字节一致。`environment-order-comparison/comparison.json`
保存测量；每个模式都有 original-pair 和 absolute-rgb-difference 图。
完整证据根目录是 `H:/PAL4/artifacts/librw-original-targets-20261107/`。

诊断创建约3700个展开环境资源，本机提交时间明显增加；它没有原生 Clump 的共享
索引几何和完整可见性流程，不能直接启用为移动端修复，也不能由桌面计时推断
Switch达到60帧。此轮生产渲染和 UI 路径未变，没有构建或部署 Switch 应用。

## 接下来的生产接线要求

1. 从原 CPK 保留不可变环境 DFF、原纹理绑定与 Atomic/材质槽身份；由 librw 公共
   Clump::streamRead 生成原生索引所有者，避免再维护一套环境渲染 DFF 解码器。
2. 保留原根/子 Frame、BinMesh 与材质槽顺序、原 flags、原球心及原始 sampler准备。
   原流读取失败不得静默回退到合并 Scene。
3. 复用已存在的共享游戏队列、分类和距离回调；跨层队列/角色提交时序、同距次序
   及原可见性需单独严格对照，不能只替换排序键。
4. 接回真实 water DFF/UVA 与原场景尾部提交；先验证原对象/材料/UV，再验整帧。
5. 验证资源替换失败回滚/8类计数、原版并排和差异图、Linux实际章节、Android EGL
   重建及渲染时间。动画、地面阴影和完整第一章仍是独立验收项。

诊断入口：`pal4_librw_gl3_probe ... NEW_OUTPUT --atomic-environment` 或
`--radial-environment`。它们显式重读原 CPK 并保留 Atomic 边界，参数不进入游戏
运行时。`compare_environment_order.py` 比较三个独立输出并导出无配准的绝对RGB差异。
