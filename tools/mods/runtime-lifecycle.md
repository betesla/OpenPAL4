# P2.1 应用级 MOD 会话与战斗适配

`mods::AcquireModRuntime()` 在游戏线程返回应用级 lease：未配置 `PAL4_MOD_ROOT` 返回空，
无 MOD 调用也不会加载原生 host；配置了根目录但包缺失、签名或解析失败则抛异常，
不会悄悄回退。Windows/Android 播放器入口持有 lease 至应用运行结束，`GetContent`、
`DevRequest`、actor/mount/native/frame/party 生命周期由同一会话提供。战斗的
`AcquirePhysicalProvider()` 只借用该会话，保留多次调用返回同一适配器的既有语义。

未配置 MOD 时不安装 ChapterInitializer；普通攻击以 `CombatNormalDamageCalculator`
原算法计算。静态检查：该实现没有 `PAL4_MOD_COMBAT` 排除条件；它始终属于
`pal4_portable_combat`：原版实现在 `physical_reference.cpp`，启用 MOD 的构建额外编入
`physical_input.cpp`，不可用它替换原版源文件。`pal4_combat_normal_attack_probability` 经
`pal4_combat_skill_execution` 传递链接该库。

测试由 `game/core/mods/CMakeLists.txt` 注册：

- `pal4_mod_runtime_no_root`：无根目录时不启动会话或创建战斗适配器。
- `pal4_mod_runtime_invalid_root`：明确配置无效根目录时必须抛错，并拒绝把缺 host ABI
  误当作通过。
- `pal4_mod_runtime_lifetime`：配置 `PAL4_PHYSICAL_FIXTURES` 后，验证战斗适配器释放时
  应用 lease 仍维持实际会话，最后 lease 释放后 DevRequest 显示 inactive。
- 既有 `pal4_physical_bridge`：原有单例适配器和物理向量不回归。

由主代理按总并行限制构建对应测试，再运行：

```powershell
ctest --test-dir <build> -R 'pal4_mod_runtime_|pal4_physical_bridge' --output-on-failure
```

结果与未覆盖场景见 [P2 开发复验](p2.md)。当前实现文件仍为 `physical_provider.cpp`，虽已将运行时对象
和战斗适配类拆分，其编译单元尚未物理拆分；宿主服务与 VM API 不依赖战斗适配对象。
