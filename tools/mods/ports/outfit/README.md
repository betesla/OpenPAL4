# 霁月流萤 0.1.32 · VK 本地移植

仅供私有移植验证，素材及测试密钥不提交、不公开发布。来源为北风 7P 作者目录 `origin/host-v2` 007a576 的正式 0.1.32 RW 包，作者给出的 ZIP SHA-256 为 `9afe595694cc7d61cb0459c6cf33585063403bc566640f39b7391ded91180800`。脚本先强制校验完整 ZIP 摘要、作者清单逐项大小和 SHA-256，再按模型转换为 VK 原有 actor P4Z1 格式；不复制 RW 脚本或原版 CPK。本地 VK 签名不代表作者签名或作者发布 VK 版本。

单个 VK 包限 64 MiB，首轮按模型拆为 `local.lm107_106`、`local.lm107_107`、`local.lm107_106j15`、`local.lm107_106j16_j17` 四包，每个模型的 DFF、阴影、贴图和动作在同一包。原始发布合计 122 资源，分别 51、49、11、11。四包用于验证完整作品和冲突，实际优先用[跨分片去重的单包](../P4.md)。不与覆盖相同 actor 的其他 MOD 混用，或在配置中明确处理冲突。基础包不改。作者称 90 段动作和两段剧情模型；CLI 成功不代表实际逐段播放或画面验证。

## 复现

```powershell
$lab='I:/PAL4/objs/mod-s4/ports/outfit'
$hostExe='I:/PAL4/objs/mod-s4/vm/pal4_mod.exe'
$base='I:/PAL4/objs/mod-s4/p3/official2'
$env:NODE_PATH='I:/PAL4/objs/mod-s0-lab/tooling/node_modules'
# 使用全新输出目录，不覆盖已有测试结果
python -B tools/mods/ports/outfit/convert.py --source "$lab/beifeng7p.lm107_tripo-0.1.32.p4mod.zip" --output "$lab/projects-new"
node tools/mods/sign.cjs keygen "$lab/new-private.pem"
# keygen 输出即 public key，下文替换 <公钥>；不要分享私钥
foreach ($m in @('106','107','106j15','106j16_j17')) {
  python -B tools/mods/build.py "$lab/projects-new/$m" "$lab/local.lm107_$m-new.p4mod" --key "$lab/new-private.pem" --host $hostExe
  if ($LASTEXITCODE) { throw "build failed $m" }
}
# verify.py 按 local.lm107_<模型>.p4mod 找文件；复现时将四包放进新的独立 artifacts 目录并保持标准文件名。
python -B tools/mods/ports/outfit/verify.py --host $hostExe --base $base --artifacts "$lab/artifacts-new" --output "$lab/installed-new" --public '<公钥>'
```

## 管理器与游戏复验

用 `play.py` 从上述验证目录安装四个签名包，同时安装 P3 目录的旧版 `demo.swim`。
真实管理器拒绝无选择的冲突并保留旧配置；脚本显式构造 122 条资源选择，验证解析后
每个文件归属。不是在 UI 手点了 122 次。之后从真实管理器的原版、启用和停用代分别
冷启动 106、107，每个测试独立复制输入。107 的流程实际还预载了 106，因此按资源键
校验各自所属归档摘要，并额外校验目标模型的同族完整性。探索和战斗待机都必须出现
像素差异，停用后必须恢复；攻击帧的粒子有变动，只比较出手帧、随机数和结算。
详见[跨作品实验](../README.md)。

## 本次结果与试玩

本次包和私有安装根位于 `I:/PAL4/objs/mod-s4/ports/outfit/installed3`，对应信任映射 `trust.json`，profile 启用四包，`profile.lock` 经宿主 apply 和 replay；资源锁中 122 项归属均已断言，停用规划不再指向这些包。签名公钥 `e01c8ebac64d7156313a3e29272affa3e0abdf5c7709565f3c52213439a9dd8b` 是本地测试密钥，不是作者密钥。`pal4.base` 从指定官方测试目录复制，源目录未改。PC 106/107 探索、战斗和停用已验证；特殊剧情模型、全动作、手机实机外观未逐项验证。

使用支持 actor MOD 的 VK 播放器、已导入数据目录与独立试玩档，示例（`$data`、`$private` 自行指定；`$private/save/10.dat` 是 106 或 `11.dat` 是 107）:

```powershell
$env:PAL4_MOD_ROOT='I:/PAL4/objs/mod-s4/ports/outfit/installed3'
$env:PAL4_MOD_LOG='I:/PAL4/objs/mod-s4/ports/outfit/actor-hits.jsonl'
& 'I:/PAL4/objs/mod-s4/vk/pal4-windows-vulkan.exe' --data $data --save-root $private --load-slot 10
```

改 `--load-slot 11` 检查 107。普通试玩不设置 `PAL4_TEST_DISPLAY`。验收应检查日志里 `actor.asset` 的来源、模型和锁，再实际观察探索、战斗及对应剧情；有需要时关闭后重进章节切换资源。

## 作品组与真实冲突回归

`projects-work` 的四个 manifest 含同一作品声明，重新签名后的产物放在 `I:/PAL4/objs/mod-s4/p4/works`；这是另一次本地测试签名，不取代旧试衣结果。使用支持作品分片的 pal4_mod 运行：

```powershell
$env:PYTHONPATH='I:/PAL4/objs/mod-s3/sdk'
python -B tools/mods/ports/outfit/verify_work.py --host <新pal4_mod.exe> --base I:/PAL4/objs/mod-s4/p3/official2 --swim I:/PAL4/objs/swim-vk/signed/1.1.0.p4mod --swim-trust I:/PAL4/objs/swim-vk/https1/offline-release/swim-trust.json --packages I:/PAL4/objs/mod-s4/p4/works --public e01c8ebac64d7156313a3e29272affa3e0abdf5c7709565f3c52213439a9dd8b --output I:/PAL4/objs/mod-s4/p4/works/acceptance
```

该脚本验证真实签名分片整组安装、未选来源冲突拒绝、122 项选择作品或 demo.swim、配置回退和停用。游戏内画面另用 `play.py` 验收。分片是管理器的压力用例，并非一定要拆包；作者侧无损合并见 [P4](../P4.md)。
