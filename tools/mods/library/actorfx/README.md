# 跨平台服装与材质：用户本地转换

该目录的工具仅导入已有的五个作者包，和运行时的通用接口分离。用 PAL4Mods 工具目录提供 `p4mod` 模块，提供已签原包和 VK 开发密钥。原作者北风7P、入口 ID、版本、公钥与原包摘要均保留；新包由移植者签发。文件、块、回执和私钥放在工作树之外。

1. `python -B transcode.py --archive <原始梨雪包> --out <私有缓存目录>`。在 Windows 上离线解压原始姿态缓存，转成平台无关的 CPVK；不执行作者 DLL。源归档和转换产物摘要均固定。
2. `python -B prepare.py --registry ../sources.json --archive-dir <四个同批发行包所在目录> --tripo <霁月流萤原包> --cache <缓存目录>/poses.cpvk --require-runtime --out <新工程目录>`。构建前用 `python -B test_editions.py` 复核路径、压缩边界、篡改和必需能力。
3. 梨雪原始工程不能直接作为可玩包：仅已匹配的 34 张贴图就超过单角色预算。运行 `python -B fit_budget.py --source <新工程目录> --out <预算版工程>`，再在 `assemble.py build` 加 `--actorfx <预算版工程>`。会重读原包签名、成员和块。不能把旧宿主仅用于审计的无能力工程交给正式打包。通用规划器应拒绝依赖缺失和同模型的两套互斥绑定。
4. 实际试穿时分别验证 `beifeng7p.lm107_tripo` 和 `beifeng7p.lm107_pearsnow`。后者依赖 `lm107_core`、`clothphysics`、`skinpbr` 同作者三包；前者是旧外观版本，不是梨雪复刻。需覆盖走路、转身、楼梯、剧情近景、战斗接管与退场；保留同场景原始蒙皮对照。只验证打包不等于验证画面。

## 接口与限制

- `rules/actorfx/<自定义键>` 指定模型摘要、角色骨架、衣装、姿态缓存及可选材质清单。同一模型不能静默接受两个动作缓存。宿主分别检查身体、核心与衣装来源；不按角色编号或包 ID 选择实现。
- `vk.actorfx.cloth@1` 以当前姿态查找缓存并插值形变。梨雪工程含 41 段动作，不执行原 Windows/CUDA 解算器，也不是任意新动作的无限制实时物理模拟。
- `vk.actorfx.skin@1` 读取皮肤和织物贴图。原版散射、角膜折射等为近似实现，不能将材质映射完整等同光学效果一致。
- 关闭相关包或缓存不匹配应保留默认渲染。运行中重新挂载的旧世代贴图必须释放，不能引用先前世代资源。

### 解码预算不是压缩包大小

以源验签和逐成员校验为前提，只把 fitbody、fitlimb、ps_gown 三张 4096² 颜色图按线性 sRGB、预乘透明度 Lanczos 重采样至 2048²。属于**有损**压缩，不替换模型、法线、其他材质或动画。转换器锁定三对来源与产物摘要，不同实现或不一致的 PNG 编码会拒绝签包；本轮 NumPy 2.4.3、Pillow 12.1.1。原工程保留，不向运行时传递豁免。

打包前必须把展开几何计入。在 107 的梨雪组合中，原数据含 221,574 个可绘制三角形；去重纹理（含从原版继承的 512² 贴图）198,216,992 字节，加 664,722 个展开顶点 × 88 字节，合计 256,712,528 字节，低于 268,435,456 字节。只压其中两张总计仍超限。这里是加载器预算，不是 GPU 显存、进程峰值或画质测试。

## 绑定、材质和真实动作复验

从仓库根运行 [复验工具](../tests/actor_replay.py)，用带 `--windows-runtime` 的封存目录，传入私有的 M01 队长为 106 / 107 的固定源档目录（10.dat、11.dat，工具校验摘要），不同测试使用全新的外部目录。

~~~powershell
$test = 'tools/mods/library/tests/actor_replay.py'
$common = @('--seal',$seal,'--suite',$actorPlans,'--slots',$slots)
python -B $test prepare @common --dist $dist --base $base --cases stock motion tripo pear wardrobe
python -B $test pc @common --case pear --data $data --ui $ui --out "$lab/pc-pear"
python -B $test pc @common --case wardrobe --model 106 --dist $dist --data $data --ui $ui --out "$lab/pc-dress"
python -B $test android @common --adb $adb --serial $serial --avd $avd --instrument-apk $runApk --case pear --data $data --ui $ui --out "$lab/avd-pear"
~~~

安卓使用[标记的独立回放实例](../../ports/android_game/README.md)且操作前核对前台 Activity。实测转镜与移动以输入后状态改变为准，不以发送手势成功为准。PC 逐帧对照用 `compare --before … --after … --out …`，只统计相同镜头、人物状态与帧的差异。签名外观须核实实际资源归属；启用步履时两套替代网格均须 44 条链接，原版不得误绑。另加 `--mode route`：PC 取首次实际命中，Android 辅以 `--restart-lab` 验证战后回场。分段暂停和截图耗时不是连续 FPS，仍需复查画面、台阶和战斗交接。

`actorfx-perf` 中 panels 是匹配面板，deformed 才表示写回了有效形变，materialHits 表示找到了材质而非像素已经显示。计数按资源世代清零；CPU 抽样时间不等于 GPU 耗时或整帧耗时。

## ClothPhysics 的独立安装依赖（VK 0.3.1）

原作者发布的 ClothPhysics 0.3.0 清单声明 SkinPBR 最低 0.5.3，原说明亦要求先启用；旧 VK 0.3.0 只声明 cloth 运行能力，没有声明该包依赖。梨雪自己的配置恰好同时声明 SkinPBR 和 ClothPhysics，因此梨雪测试能通过，却没有覆盖单独启用 ClothPhysics 的缺失前置。本次仅补依赖选择，不修改宿主、模型、材质或动画算法；要求实际已有的 VK SkinPBR `>=0.6.4`，不假定 RW 0.5.3 可以作为 VK 包运行。

先按前述流程准备**完整、已验签**的五包源工程、受限三图预算版和 `store`；其原项目和原作者包不改。下列输出必须是同一卷的新目录；实体验签会重复读取输入和资源，可能耗时，操作应由构建主控在空闲时调度：

```powershell
$src='<已有完整五包预算版根目录>'; $new='<同一卷不存在的新目录>'
$env:PYTHONPATH='I:/PAL4/projects/pal4plus-mods/tools'
python -B tools/mods/library/actorfx/upgrade_dependencies.py --source $src --registry tools/mods/library/sources.json --out $new
# 将 $new 而不是旧 $src 作为 assemble.py build 的 --actorfx。
python -B tools/mods/library/actorfx/test_dependency_upgrade.py
```

脚本先用现有 `editions()` 重验原作者 P-256、来源、项目及全部资源块；随后只在新目录复制项目清单、硬链接不可变内容块/资源，修改新副本的 ClothPhysics 清单和收据，再重新完整验证。**硬链接共享字节：新旧内容资源必须始终视为只读，不可原地编辑任何链接文件**；跨卷失败并清理自己新建的目录，不复制私钥、不改原始素材、不绕过验签。原来的源包及 VK 0.3.0 可保留。禁止拿只有三个增量贴图的局部目录作为完整五包根。

现有 `assemble.py` 的 portEdition 机制生成新 ClothPhysics **VK 0.3.1**（原作者、源签名、`origin.version=0.3.0` 不变），以及为更新精确依赖而生成新梨雪 **VK 0.2.5**（原作仍为 0.2.3；原预算版 VK 0.2.4 可回退）。梨雪仍钉现有预算版核心 0.2.4、SkinPBR 0.6.4 和新 ClothPhysics 0.3.1；非预算旧工程则仍用核心 0.2.3，但不代表旧版材质预算可以运行。旧工程未执行迁移时保留原先输出，不能把旧版本冒充这次修订。

验收须用新签名包和实际 host/管理器：只选 ClothPhysics 时自动发现 SkinPBR 前置或明确提示缺依赖，拒绝缺失/低于 0.6.4，补齐后正常规划；梨雪需与三项前置同时启用、与 tripo 冲突，禁用/卸载前置应由管理器提示，失败时锁不变。PC 和 Android 都应核对安装/生效锁及版本回退；各端原版无包时不变。此项只恢复依赖，不证明 41 段衣料、皮肤/眼部近似、换装、帧率或画面已完整实测。
