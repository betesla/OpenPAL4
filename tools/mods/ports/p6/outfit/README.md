# P6 · 霁月流萤手动试玩包

移植北风 7P 正式 RW 版 0.1.32 的角色资源，不带 RW 代码或原版存档。保留作者原设计：两个原版换装模型（106、107），两套独立剧情模型（106J15、106J16_J17），相应 DFF、简化阴影、贴图及全部动作；不新增换装按钮。原版剧情和换装仍决定请求哪个角色模型；缺少未被作者覆盖的原版资源时沿用原宿主的读取规则。人物外观效果、骨骼动作和剧情实际触发必须在玩家手机上另行验收。

资源 122 项的原始字节已逐项与发布 ZIP 对照，归档输入摘要固定为 `9afe595694cc7d61cb0459c6cf33585063403bc566640f39b7391ded91180800`；跨四个模型目录按原字节去重，102 份载荷构成一个 64,269,176 字节的签名包，未缩图或降低动作精度。此本地测试包由用户指定密钥签名，不冒充作者原签名，也不表示对外发布授权。

## 复现

在工作树根运行，输出必须是新目录，不改变原始 ZIP、旧实验包或现有玩家数据：

```powershell
$env:NODE_PATH='I:/PAL4/objs/mod-s0-lab/tooling/node_modules'
$src='I:/PAL4/objs/mod-s4/ports/outfit/beifeng7p.lm107_tripo-0.1.32.p4mod.zip'
$key='I:/PAL4/objs/mod-s4/ports/events/v1/private.pem'
$hostExe='I:/PAL4/objs/mod-s4/vm/pal4_mod.exe'
$base='I:/PAL4/objs/mod-s4/p3/official2'
$out='I:/PAL4/objs/mod-s4/p6/outfit/release-new'
python -B tools/mods/ports/p6/outfit/build.py --source $src --out $out --key $key --host $hostExe --base $base
python -B tools/mods/ports/p6/outfit/verify.py --source $src --root $out --host $hostExe --report I:/PAL4/objs/mod-s4/p6/outfit/verification-new.json
```

已生成包在 `I:/PAL4/objs/mod-s4/p6/outfit/release/library/local.lm107_compact.p4mod`。同目录 profile 以 `pal4.base` 为基础启用 `local.lm107_compact`；`trust.json` 含该包公钥，`profile.lock` 为真实 CLI 计划锁，`verification.json` 记录源与全部 122 项逐字节核对和 native replay。与其他作品合并时，仅导入该 `.p4mod`、对应公钥及启用 ID 后重新规划锁；不要同时启用旧 `demo.swim` 或其他覆盖相同 actor 资源的包，除非玩家明确解决冲突。不要把本目录里的基础包覆盖到其他组合。

CLI 签名／回放成功不代表游戏已加载或 Android 视觉验收；106／107 两个私有试穿档和特殊剧情档需由主代理准备并分别检查实际资源来源、探索、战斗及剧情动作。普通主档和原始资料不应修改。
