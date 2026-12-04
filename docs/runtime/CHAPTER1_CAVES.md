# 第一章洞穴资源检查

2026-11-12最新：从新游戏已完成五次真实迷宫随机战斗并回场，触发func2003；停止追击服务接线已补并通过原CSB合同。独立原版11100存档已实际加载并绘制M01/2墓室，func2005中的诗词窗口0自然完成，本轮600秒到期exit5且无新运行错误。完整第一章及Switch真机仍未验收；以下早期资源探针保留历史范围。

2026-11-04更新：当前优先打通主线，L01已接入实际members读取并通过原包受控探针；下文较早的“生产者未确认／常量空列表”说明保留为历史，不再作为当前阻塞。最新状态和范围见[第一章主线推进](CHAPTER_MAINLINE.md)。完整ChapterHost入洞与战斗仍未通过。

2026-10-28：M01/1和M02/1已从用户原CPK重新准备并核验图形/怪物模型输入。怪物拥有者、巡逻/路径和战斗尚未接入，未开放完整洞穴玩法；离开青鸾峰仍未验收。

| 场景 | 当前证据 | 后续工作 |
| --- | --- | --- |
| M01/1 石沉溪洞 | 原包257份输入全部重新提取核验；28份模型缓存（含401/402），8条原怪物记录已通过主机/安卓对照 | 实例资源拥有者已独立验证；继续接世界注册、行为、路径与接敌 |
| M01/2 | 两个sector的UV0共13条含非有限值；SDK和便携原包解析均保留 | 对照原版实际绘制与 GLES 行为，不直接归零或删三角形 |
| M01/3 | 缺Box71LightingMap；SDK及便携原包世界加载成功 | 对照原版纹理搜索和缺失光照贴图的绘制效果 |
| M02/1 | 原包104份输入全部核验；25份模型缓存（含405/407/408），12条原怪物记录可解析 | 实例资源拥有者已独立验证；继续接世界注册与玩法，其余分区继续准备 |

## M01/3 纹理缺失的原版证据

同一原包中 `1\Box71LightingMap.dds` 存在，`2\Box71LightingMap.dds` 和 `3\Box71LightingMap.dds` 均不存在。不能仅凭名称相同将区域 1 的贴图用于区域 3。

IDA 中 `RW_TextureStreamRead`（0x76FC10）在 `RW_TextureRead` 找不到纹理时跳过纹理扩展并返回空指针；`Material_StreamRead`（0x782920）将其结果写入材质，未在该位置直接因空指针中止。`GameWorld_Cleanup`（0x661030）销毁世界后，根据 BSP 等资源路径生成字典键并从管理器移除。上述证据只说明普通纹理读取和场景清理的局部行为，尚不能确定 lightmap 插件缺失贴图时的加载结果、绘制效果或跨场景字典复用。需要用原版或 SDK 对实际 M01/3 做加载和绘制对照后再改变便携解析器。

PC SDK 测试 `--cave-worlds` 使用项目的 CPK 纹理回调，逐区加载并释放世界，统计 SDK 内存中的 UV0 和纹理请求。用户 `I:/Games/original` 的 `m01.cpk` SHA-256 为 `B7C1F7FE2D6EBC919ECF3977BAD9A1A14BF03B63D534258EB56F080A96F5CF5B`：

| 分区 | SDK 加载 | sector | 含非有限 UV0 的顶点 | 缺失纹理请求 |
| --- | --- | --- | --- | --- |
| 1 | 成功 | 38 | 0 | 0 |
| 2 | 成功 | 3 | 13 | 0 |
| 3 | 成功 | 77 | 0 | 15，首个为 `3\Box71LightingMap.png` |

另一份 `H:/PAL4/Games/PAL4_original_steam` 的 M01 包大小不同，得到相同统计。SDK 保留异常 UV，且缺失纹理时世界仍可创建；这不是原游戏实际帧的证明，也不能确定 GLES 对非有限纹理坐标的效果或缺失 lightmap 的管线行为。诊断未绘制画面，缺失计数是请求次数而非不同文件数。PC 测试用 `/DWIN32 /D_WINDOWS /EHsc /utf-8` 构建，旧 AngelScript 等第三方源文件有编码警告；不作为发行构建。

便携 BSP 解析现对 UV0 保留原始浮点位值，位置、UV1 和其他数值仍按原有规则校验。主机和安卓 x86_64 模拟器从同一 CPK 直接解析 M01/2，均得到 5250 个展开顶点引用，其中 43 个引用含非有限 UV0；该统计按三角形引用计数，与 SDK 的 13 个源顶点不直接相等。输入包 SHA-256 为 `0e285b9493601115bf4a984b8888a0b2fc290c69edbe812f5425915c06ce2e1e`。主机场景装载合同测试通过，Switch 共享世界库交叉编译通过。未进行 GPU 绘制或完整章节验证。

2026-11-12 对 `I:/Games/original/gamedata/PALWorld/M01.cpk` 的只读定位：BSP sector 1 的 draw 44 有 9 次异常引用、sector 2 的 draw 61 有 34 次；均为材质 2，基础纹理 `dt`，光照贴图 `Box06LightingMap`。13 个源顶点的 UV0 两个分量均为 `0xffffffff`。原游戏 `0x51D6C0` 的世界管线绑定材质基础纹理和 dual texture，并选择 `RtkWorldLtMap` 绘制；不能假设该通道未使用。原 SDK 保留数据并加载成功并不证明 D3D9 对这些采样的最终像素，GLES 行为也未验证，因此桥接器现有 finite gate 尚未修改。原包定位合同：

```text
cmake --build <启用 BUILD_TESTING 的独立主机构建目录> --target pal4_m01_uv_inventory --parallel 3
<独立主机构建目录>/pal4_m01_uv_inventory <原游戏gamedata目录>
```

探针检查材质名称、两个绑定、13 个源顶点的位模式和 43 次引用；它不绘制，不验证通关或跨 GPU 像素一致性。

同日诊断将两个 draw 原始顶点及两张解码后的原纹理导出到 `H:/PAL4/artifacts/m01-uv-original-input-20261112`，其中异常 UV 保持原位模式。Windows D3D9 HAL 在隐藏窗口、无 Present 的 800x600 离屏目标上使用固定双纹理管线绘制两批次，结果在 `H:/PAL4/artifacts/m01-uv-d3d9-fixed-20261112`；同输入通过 librw geometry 和 `Pal4Pipeline` 得到 `H:/PAL4/artifacts/m01-uv-gl-20261112`。后者 EGL 无权访问 render node，使用软件渲染。按 RGBA、相同图像方向直接比较，draw 44 有 94533 个 RGB 不同像素（平均通道绝对差 0.2842），draw 61 有 114567 个（0.3949）；这些管线不同，数值不是对原游戏 effect 或 Switch GPU 的等价证明。D3D9 实际 `RtkWorldLtMap`、驱动差异、相机及原帧仍需对照，不据此改变生产 gate。

探针可使用定位程序的可选第三参数导出到全新目录；D3D9 目标为 `pal4_d3d9_m01_uv_oracle`，EGL 目标为 `pal4_librw_host_m01_uv_contract`，各接受输入目录和全新输出目录。不要将导出的游戏资源纳入发行包。

原 effect 对照已运行：先用 `pal4_m01_uv_inventory <gamedata> <新输入目录>` 导出原顶点、解码纹理和每批次亮度、饱和度及材质色。将 `d3d9_alpha_oracle` 配置为 Win32，构建 `pal4_d3d9_m01_uv_effect_oracle`；该目标使用已审计的 October 2004 D3DX 包装器，参数为 `<新输入目录> <原CPK提取的ltMap.fx> <新D3D输出目录>`。EGL 的 `pal4_librw_host_m01_uv_contract` 接受 `<新输入目录> <新GL输出目录>`。最后运行 `python tools/portable/librw_gl3_probe/compare_m01_uv.py <新D3D输出目录> <新GL输出目录> <新比较目录>`。两个 GPU 步骤须串行运行；所有构建合计最多十个并行任务，软件 GL 设置 `LP_NUM_THREADS=2`。

两端采用相同原始纹理、UV 位模式、亮度、饱和度、材质色、线性过滤、重复寻址和 800x600 顶视投影，关闭深度/雾/混合，采用 D3D9 像素中心。D3D9 的预变换顶点将材质色乘入 8 位顶点色，GL 在着色器内相乘，非白色材质可能有量化差；原游戏现场摄像机、实际状态和 Switch GPU 仍不在此合同范围。对照必须使用原 effect 输出，先前固定管线结果仅为控制组。

2026-11-12：原 CPK `M01.cpk` SHA-256 `b7c1f7fe2d6ebc919ecf3977bad9a1a14bf03b63d534258eb56f080a96f5cf5b`；既有提取的原 `ltMap.fx` SHA-256 `80f4556a4d89f6add0e798986e2c95f77e9c7733b6c6f800031f960a36543781`，来源 `MatFX.cpk` SHA-256 `c877b02309d142cdc1458f5ea71f0978c4f1788ef9a79d32440f00db7c45ee72`。两端实际参数相同：saturation `(0.87, 0.95, 1)`、brightness `0.04`、材质色 `(150/255, 150/255, 150/255, 1)`。D3D9 HAL 为 RTX 4080 SUPER，隐藏窗口不调用 Present；EGL 无法访问 `/dev/dri`，回退 Mesa llvmpipe。两端上传前逐位检查 UV0，draw 44 和 61 分别保留 9 和 34 次 `0xffffffff` 双分量引用，采集及比较均退出 0。

结果位于 `H:/PAL4/artifacts/m01-uv-d3d9-effect-20261112`、`H:/PAL4/artifacts/m01-uv-gl-effect-20261112` 和 `H:/PAL4/artifacts/m01-uv-effect-comparison-20261112`。draw 44 有 64605 个 RGB 像素不同、最大 RGB 通道差 79、平均通道绝对差 0.1023；draw 61 为 86055、128、0.1418。两者差异坐标范围均为 `(20,20)` 至 `(779,580)`，比较没有配准或排除边缘。此结果展示两条受控路径存在差异，但硬件、材质色量化及原游戏帧状态不一致，不能将差异归因于 NaN，也不足以决定跨平台兼容转换；生产 finite gate 保持不变。

2026-11-12 同后端控制组已收敛 UV 语义：输入使用带原材质 settings 的 `H:/PAL4/artifacts/m01-uv-effect-input-20261112`，不是较早缺少 settings 的 original-input 目录。原 effect oracle 与 GL oracle 均支持可选末参数 `raw`（默认）、`zero-corner`、`zero-triangle`。三个模式先逐位核验原输入，再分别保留全部 UV、仅替换坏角的 UV0、或将含坏角三角形的全部 UV0 置为零。位置、UV1、颜色、纹理及 effect 均不改；`context.txt` 记录原 NaN 角数、受影响三角形和改动角数。

D3D9 的 `m01-uv-d3d9-controls2-{raw,zero-corner,zero-triangle}-20261112` 对照中，仅坏角归零分别产生 20265、21250 个 RGB 不同像素，整三角形归零则两个 draw 的全部 RGBA 字节完全相同、SHA-256 一致。GL 同样得到仅坏角归零差 20280、21522 个 RGB 像素，而整三角形归零全部 RGBA 字节相同。精确报告位于 `H:/PAL4/artifacts/m01-uv-d3d9-corner-comparison-20261112`、`m01-uv-d3d9-triangle-comparison-20261112`、`m01-uv-gl-corner-comparison-20261112` 和 `m01-uv-gl-triangle-comparison-20261112`。draw 44/61 分别有 6/17 个受污染三角形，共 23 个；逐角归零假设已被否定。此前 D3D/GL 间颜色差仍独立保留，本结果不宣称跨 API 全帧一致或 Switch 硬件验收。

生产桥接器新增 `BspDiffuseUvUpload`，仅原始 BSP 来源、非 DFF、双纹理、无 UV 动画且 UV0 恰为双 `0xffffffff` 的三角形进入兼容路径。上传时将该三角形的全部三个独立展开角的 UV0 置零；原 `Scene` 与 indexed `BspWorldSource` 保留原位模式，邻接有限三角形和 UV1 不改。其他 NaN、无穷、缺少原 BSP 来源、未引用异常 UV、单纹理异常和数值字段仍拒绝。兼容 draw 的非恒等运行时 UV0 变换明确拒绝，防止零坐标被平移后改变 NaN 恒定采样语义。`pal4_bsp_diffuse_uv_upload_contract` 为独立 CPU 正反合同；原包 `pal4_m01_uv_inventory` 另检查 23 个上传三角形与所有有限三角形的逐位保持。HOST 构建、独立 CPU 合同及原包23三角形/有限邻角逐位合同均已通过。`departure-sdl-bsp-uv-compatible-20261112` 真实走到墓室，已越过 UV 上传，随后首错为旧入口强制检查 `missing or duplicate scene initializer void M01_2_init()`。该段未绘制完整墓室帧，实际相机和 Switch GPU 未验收。

M01/3 从原包解析时，光照贴图不存在表示为无第二纹理；贴图存在但解码失败仍报错，普通纹理缺失仍报错。原版重建的 `WorldSectorLightmapPipeline::RenderCallback` 在双重纹理为空时走普通绘制；现有 GLES 路径在无光照贴图时不应用光照参数。主机和安卓模拟器对上述同一包均得到 78729 个展开顶点、802 个绘制批次，其中 23 个无光照贴图；该数字包含原本未引用光照贴图的批次，不等同于缺失请求次数。测试覆盖缺失及解码异常，主机 N01 原包装载通过，Switch 共享场景库交叉编译通过。实际 M01/3 的 PC 与 GLES 画面尚未比较，不能据此声称画面一致。

## 原始输入准备

`prepare_original_arena_inputs.py`复用`collect_inputs/package_location`，按转换清单定位原CPK成员，在新的独立目录提取；不修改游戏、旧解包目录或已有输出。每份输入保存来源、大小和SHA256，失败清单保持complete=false；完成后重新转换并运行已有`verify_arena_sources.py`核对，不沿用旧缓存的通过状态。

例：

```
py -3 tools/portable/prepare_original_arena_inputs.py <用户gamedata> <旧解包根> <新原始输入根> --manifest <场景manifest.json> --reader <CPK读取工具>
py -3 tools/portable/prepare_android_arena.py <新原始输入根> <新缓存根> --world M01 --scene 1 --inspector <场景检查工具>
py -3 tools/portable/verify_arena_sources.py <新场景manifest.json> <用户gamedata> <新原始输入根> <报告.json> --reader <CPK读取工具>
```

这条准备链仍以已有转换清单列举输入，尚非运行时自动解包/缓存生成。若原模型引用集合变化或原成员不存在，保持失败，不能把成功提取当作图形正确。独立工具4项测试覆盖原包字节来源、目录隔离、失败记录和清单越界。

本机新原始输入分别在`prepared-data/chapter1-original-inputs`与`chapter1-original-inputs-m02`，新缓存及核验报告在`H:/PAL4/objs/pal4-android/prepared-data/chapter1-original-runtime`。M01的104份、M02的39份输入与旧解包目录不同，旧失败报告保留在chapter1-caves，不再作为新缓存的状态。

## 怪物模型与权重

按原记录中的模型ID去重生成`arena/<world>/<scene>/monsters/<id>.p4a`，保留全部已有ANM。实例名称、坐标、状态和配置继续读原mstInfo.mst，不写入替代出生点。

407原DFF的3条权重为1.0000001192092896，已与palactor.cpk提取SHA256核对一致。原转换器/运行时逐权重<=1误拒绝此资源；现保留原始值，只检查非负、有限与既有总和0.002容差。不归一化、不钳制；测试检查0x3f800001位模式不变及1.003总和失败。

401/402/405/407/408在主机与安卓独立工具中读取，并对每个缓存动作五个时刻采样，标量诊断相符；报告`monster-model-probe.json`。这是有限值/装载检查，未进行原RenderWare逐顶点或实机渲染对照，不代表怪物已显示或参与战斗。

新缓存只传到安卓独立探针目录，没有替换当前游戏场景；未传Switch。目录含用户资源，不属于公开运行时包。怪物记录读取见[场景怪物](SCENE_MONSTERS.md)。
