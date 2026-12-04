# Combat 动画命令运行时

`CombatAnimationCommandOwner` 将共享 `CombatAnimationCommandProcessor` 的命令接口接到
Physical 子任务、当前人物模型和场景 `EffectPlayback`。处理器对应原版 `0x556BB0`；
仓库归属分类器目前对该地址返回 `OWNERSHIP_REVIEW_REQUIRED`，仍需完成归属审查。

## 所有权与调用顺序

- 每个活动消息子任务拥有一个 command owner。Physical 类型要求任务的 `+60` 和 `+276`
  为同一 actor token；显式 message 类型只读取 216 字节任务中的 `+60`。owner 持有 registry
  lease，并使用任务 `+96..215` 中五个 24 字节槽作为
  唯一的效果句柄及绑定文本存储。任务、registry、效果组和帧速率引用须比 owner 活得久。
- `Process` 读取当前模型动作的 AMD 消息参数，处理 `EF`、`EFS`、`TMS`、`RTM`、
  `WPHIDE` 和 `WPSHOW`。Physical 的目标查询返回零，不将任务的 `+280` 当作 `T1`。
- `hook_ef_pos` 使用模型的位置和旋转；命名 hook 使用当前 pose 和实例矩阵。场景必须在
  每次 Combat `EffectPlayback::Advance` 前对活动 owner 调用 `SyncAttachments()`，并在
  替换模型或释放任务之前退休对应 owner。附件同步期间模型及 playback 不得替换。
- 任务销毁前调用 `ReleaseTask`，清理槽和文本、解除仍存活效果的任务关联并释放 lease。
  析构也会清理未释放的任务，因此底层任务内存及依赖必须保持有效。
- StopAction 的 `ReleaseSlot` 对单槽执行原 handle Release(force=false)，写回实际槽；
  它不同于 EFS 命令使用的 Stop。generic message 接入尚待原资源集成验证。

每个 Combat 效果组使用一个 `CombatEffectMessageOwner`，同步转发真实 Dialog 的
`effect_message`。24 字节载荷和文本位于同一 `ObjectMemory`，句柄为前两个字；
`OwnsEffectEvent` 和 `ReadEffectEvent` 只在该事件的同步分发期间有效。监听器和 typed
payload owner 均独占绑定，须在 router、效果组及内存销毁前解绑。

`AttachedCast` 当前是每个效果的 typed 字段，仅供此任务关联使用，不是通用 Dialog XML
配置写接口。其他效果配置及 facet 并未因此获得支持；不支持的路径仍须单独实现和验证。

## 验证边界

原始 `HW_TH03.1` 消息测试已用 Effect.cpk 运行通过，检查 `ATK` 的句柄、载荷和同步生命周期。
真实 M01 Physical 集成仍需验证非空 AMD
命令、效果创建和替换、自然完成、任务清理、hook 逐帧更新及模型退休顺序。还需核对
绑定旋转的叠加规则、动画回调中重入采样的行为，以及效果创建阶段是否同步发消息。
这些检查完成前，不能将本模块视为首战或设备性能验收。
