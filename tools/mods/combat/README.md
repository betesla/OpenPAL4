# S2 · 用一个可移植的包计算真实物理普攻

[实施手册](../../../docs/architecture/VK-MOD系统实施手册.md) · [前置工具链](../README.md) · [物理公式](pal4.base/src/physical.ts) · [Wasm 叶函数](pal4.base/src/f32.c) · [回归用例](../../../game/tests/mods/physical_tests.cpp)

在独立分支 `feature/vk-mod-s2` 验证，**不属于主发布包**。Windows VK 实验构建选 `PAL4_MOD_COMBAT=ON`。默认构建和旧重建目标仍选择原公式。两者是编译选项，不是运行时回退：实验播放器链接 `physical_input.cpp`，不链接 `physical_reference.cpp`；未配根目录、缺失基础包或没有 `combat.physical@1` 都报错。请使用本目录的 `pal4.base`，不是 S1 的同名装载示例。

## 链路与检查点

1. [Windows 播放器](../../../game/ports/windows_vulkan/player_host.cpp) 在进入游戏之前加载并持有[提供者](../../../game/core/combat/physical_provider.h)，缺包直接报错退出，避免创建一半的战斗场景。[LiveBattle](../../../game/app/combat/live_battle.cpp) 在游戏线程复用同一个实例，借给 battle_session、battle_flow。最后一位持有者退出即销毁。一次 AMF 命中动作的整组目标共享同一代；直接调用 Handle 也有保护。任一内部调用异常退出会废弃待切换代。不是整场战斗锁代，也不对已经发生的战斗事件做逆操作。
2. [命中与概率](../../../game/core/combat/combat_normal_attack_probability.cpp) 只在 Physical 分支[按原序读出](../../../game/core/combat/physical_input.cpp)属性、系数和六个原始抽样。没有指针或 RNG 接口进入包。TS 以 Math.fround 保留 f32 存储位置，返回两路有限 f32，保留负零。扩展攻击、技能和魔法不经过这一入口。引擎仍然唯一负责命中、截断、HP、反伤与事件。
3. 只有负的主 HP 变化进入私有 `physical.magnitude`，内部调用同包 Wasm `absolute_bits` 清除 f32 符号位。Before 的参数是负变化值；After 拿到正伤害量，最终由入口还原为负。零、治疗和次要伤害不吃增伤。Wasm ABI 传 i32 位型，不对浮点值做整数截断。
4. [调度器](../../../game/core/mods/runtime.cpp) 依次执行 Before、嵌套 Around、原体或唯一 Replace、After。Around 可短路，调用 next 两次会报错。按阶段用 `hookOrder` 显式调整顺序，不能绕开硬依赖；冲突的 Replace 必须有可复用的选择或用 `replacements` 明选一个。失败时保留旧代。见[解析规则](../resolution.md)。
5. [引擎桥](../../../game/app/mods/combat_bridge.cpp) 只传 UTF-8 快照、f32 结果和诊断，避免在 MSVC 和 MinGW 间传递 C++ 对象。Windows 的 `pal4_combat_host.dll` 是随引擎构建的解释器，不是 MOD。Linux 直接链接对应宿主。每个包只做一次 TS/wasm32 作者构建；玩家侧不需要 Node、Clang 或平台版 MOD DLL。

## 独立构建与验收

在独立工作树根执行。沿用 [S1 准备步骤](../README.md) 的 `$s`、`$cc`、`$clang`、`NODE_PATH` 和依赖目录。`$out` 为新建树外目录；包和回放使用不存在的新子目录，防止误读旧回执。示例使用单配置 Ninja，各命令依次执行，非零即停。

~~~powershell
$out = 'I:\PAL4\objs\mod-s2-new'
$root = "$out\packages"
$vm = "$out\vm"
cmake -S game/core/mods -B $vm -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON `
  "-DPAL4_MOD_DEPS=$s\deps" "-DPAL4_PHYSICAL_FIXTURES=$root" `
  "-DCMAKE_C_COMPILER=$cc\gcc.exe" "-DCMAKE_CXX_COMPILER=$cc\g++.exe"
cmake --build $vm -j4
python -B tools/mods/combat/prepare.py --host "$vm\pal4_mod.exe" --clang $clang --root $root
python -B game/tests/mods/fixtures.py "$vm\pal4_mod.exe" "$out\fixtures" --clang $clang
$env:PAL4_MOD_FIXTURES = "$out\fixtures"
ctest --test-dir $vm --output-on-failure --no-tests=error -j1
~~~

[prepare.py](prepare.py) 生成签名库、信任表、profile、每包 SDK、两种排序和测试请求序列。默认用一次性密钥；需要重签时传 `--key <本地开发密钥>`。私钥不进包。正式玩法示例只有 `pal4.base`、[增伤](demo.power/src/power.ts)、[封顶](demo.cap/src/cap.ts)；`test.*` 是默认不启用的负例和语言交换探针。可用 `pal4_mod plan <library目录> <trust.json> <cap-last.json或power-last.json>` 检查顺序。

Windows 游戏侧使用[现有 VK 播放器](../../../game/ports/windows_vulkan/README.md)的 MSVC x64 依赖与单独 CMake 缓存。用 VS 开发者终端，`$vk` 必须指向本工作树的新构建目录，不能拿发布缓存改参数。以下示例在已指定 SDL2、SDL_mixer、mpv、Vulkan SDK、原碰撞头文件等路径的 VK 配置上增加两项 MOD 路径：

~~~powershell
$vk = "$out\vk"
cmake -S game/ports/windows_vulkan -B $vk -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DPAL4_VULKAN_PLAYER=ON -DPAL4_VULKAN_LIBRW=ON -DPAL4_VULKAN_SCENE=ON `
  -DPAL4_VULKAN_SDL=ON -DPAL4_VULKAN_RMLUI=ON -DPAL4_MODERN_GAMEPAD=ON `
  -DPAL4_PORTABLE_OPENAL=ON -DPAL4_MOD_COMBAT=ON "-DPAL4_MOD_DEPS=$s\deps" `
  "-DPAL4_COMBAT_HOST_FILE=$vm\pal4_combat_host.dll"
cmake --build $vk --target pal4-windows-vulkan pal4_combat_actor_start_contract -j6
~~~

使用与此 VK 构建匹配的 SDL2、SDL2_mixer、libxmp、libmpv 运行库。`PAL4_COMBAT_HOST_FILE` 让 Ninja 把引擎 DLL 同步到私有 exe 旁。若自行部署也可不指定，须将 DLL 放到 exe 目录，不能放在 MOD 库。`$data` 是本地原版 gamedata，旁边有匹配的 UI。`$slot` 是 M01/1、10600、天河约 (513.444,42,368.390) 的 0.dat 原始测试档。本仓库不分发游戏数据或存档。

~~~powershell
python -B tools/mods/combat/verify.py --actor "$vk\pal4_combat_actor_start_contract.exe" `
  --root $root --data $data --output "$out\acceptance"
$opts = @('--exe',"$vk\pal4-windows-vulkan.exe",'--data',$data,'--slot',$slot,'--root',$root)
python -B tools/mods/combat/live.py @opts --output "$out\replay-base"
python -B tools/mods/combat/live.py @opts --output "$out\replay-hot" --hot --compare "$out\replay-base"
# verify.py 在私有 abi 副本中移走了基础包。要求正常返回错误码 1 而不是异常终止。
python -B tools/mods/combat/live.py --exe "$vk\pal4-windows-vulkan.exe" --data $data --slot $slot `
  --root "$out\acceptance\abi" --output "$out\missing" --expect-missing
# 可选：剧情战全减伤；只观察至第三次物理结算，不走完整章。
python -B tools/mods/combat/live.py @opts --output "$out\story" --story --hot
~~~

[live.py](live.py) 每次重枚举当前 3840×2160 屏，使用测试屏策略和隐藏播放器、空白私有配置以及存档副本。野外战通过[移动路线](m01-field.txt)接敌，不改站位、敌人血量或公式输入；等待胜利和返回场景后正常退出。剧情探针用原有测试定位接口放到记忆事件前，由移动触发原剧情；第三次动作完成后主动停止，不能当作章节通关。`receipt.json`、`hits.jsonl`、标准错误和 `logs/combat-inputs.jsonl` 分别保留断言、逐击来源、随机数与 HP、游戏观察。不要用另一战的数字替代同一测试点对照。

## 不经测试脚本的热换

设置进程环境 `PAL4_MOD_ROOT` 指向上面的包根目录，可选 `PAL4_MOD_LOG` 指向可写的 JSONL 文件。正常使用**不设置** `PAL4_MOD_STEPS`。战斗中先把新包写到库外并原子替换，再把完整请求以临时文件写好、原子改名为根目录的 `request.json`。例如：

~~~json
{"id":"preview-20","profile":{"base":"pal4.base","enabled":["demo.power"],"settings":{"demo.power":{"percent":20}}}}
~~~

每个新请求用不同 ID。当前实现于物理计算后、扣血前检测请求，验证包并初始化候选；这击仍用旧代，动作成功结束才提交。失败记录错误，修正后再提交；中止动作会丢弃候选。`profile.json` 是播放器启动配置，新代在同次运行中跨战斗保留。请求不会改写启动配置或玩家存档；若不希望重启后再次读取请求，提交后移走 `request.json`。`PAL4_MOD_STEPS` 仅把同一套请求处理固定到指定击次；[verify.py](verify.py) 还直接通过引擎 ABI 检查文件热换、同动作多目标、异常中止、重试和卸包。

## 本轮结果

| 检查 | 结果 |
|---|---|
| 同一批签名包，Windows x64、WSL Linux x64、Linux ARM64（QEMU 用户态） | 各 5/5 CTest；运行时及真实引擎 ABI 各测 516 组主/次 f32 位、取值顺序和抽样次数。旧公式独立测试覆盖扩展攻击、技能、魔法。 |
| 组合 | 先 +20% 再封顶：90 → 108 → 100；反序：90 → 90 → 108。TS 与 Wasm 双向 Before/Around/After/Replace；两 Replace 无选择拒绝，有选择仅执行一个。 |
| 原数据结算 | S0 的命中、C2 挡伤两次重放与留样一致。受控结算还检查反伤、次要受击目标、致死与零伤害。固定 seed=1，每击恢复 210 HP、9 次抽样一致：184 / 178 / 170。 |
| Windows VK 野外战 | 天河 1001 对两只 2501。两跑的三组输入和 27 条 RNG 日志相同。首击不受错误更新影响；第二击由敌人攻击，天河 197 → 176，+20% 后 197 → 172；第三击主伤害量 36.4376 → 54.6564，均受目标剩余 30 HP 限制。战后场景 HP 同样为 176 / 172。 |
| Windows VK 剧情战 | 请求 2579，目标 reduction=1，三次物理攻击目标均为 3000 → 3000。只证明完全减伤，不用来证明增伤。 |

**范围：** S2 是可信本地包的同步切片。动态 Hook 目前覆盖作者工具支持的数值函数及 Wasm 纯叶函数，不是任意二进制函数。脚本执行错误不承诺回滚任意副作用。没有跨帧 VM 堆迁移、MCP、GUI 编辑器或非 Windows 真机结论。见[解释器限制](../guest.md)。
