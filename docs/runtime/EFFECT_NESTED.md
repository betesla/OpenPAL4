# 原包嵌套特效接线与验证边界

2026-11-10，`HW_TH03.1` 的外层 EffectObject、内层 H_TH03 和
PlayEffect／StopEffect／Message 任务已组合。运行时从原始 effect.cpk
读取 XML、纹理及模型到内存，不需要离线生成缓存。

## 所有权与复用

`EffectNested` 复用共享 EffectObject 配置、启动、更新、停止、变换和队列算法，
实际拥有一个 `EffectDialog`。外层 Position／Rotation／Scale 修改真实子 Frame；
内层粒子、Cylinder、Strip 等仍使用现有对象及任务，不另建特效调度器。
实例统计使用已有 `EffectObjectCounts`，构造失败与自然退休都归还实际所有者。

父 Dialog 的 83／88 字节从真实 owner 动态读取，不能用嵌套对象自身 loop 标记
代替父状态。重复模板仍有独立实例；GPU 缓存按 Dialog 生命周期身份持有和清理。

MessageTask 经实际 EffectObjectQueue 分派。场景 Arena 的原 callback556AD0
只清空临时 EffectHandle；本实现显式绑定这个消费者。Combat ActorManager 的
callback53CE60 是另一个入口，不能用 Arena 回调代替攻击／伤害处理。

原嵌套 Render 的距离判定只控制自己的 NoOpDraw；子对象仍为独立队列成员。
当前渲染器递归访问子 Dialog，按各自真实队列成员及可见性提交。
嵌套门控复用共享 EffectObjectRenderer，并读取子 Frame 的 LTM。

## 已取得的证据

证据目录：`H:/PAL4/artifacts/switch-effect-nested-20261110/`。

- `linux-contract3` 与 `android-contract3`：完整 HW_TH03.1 自然退休，
  167 次更新、122 个嵌套活动帧、一次 WE049 请求、一次 ATK 消息（ID0）。
  两种构造失败路径及父 byte88 与自身 loop 不同的情况也通过。
  `result.json`、`playback-final.json`、`playback.jsonl` 原始字节完全相同，
  对照结果为 `contract3-comparison.json`。
- `maze-linux2` 与 `maze-android2`：同一普通输入路线均越过原 instruction1456，
  到 M01／剧情10600／func2002 instruction1889，失败于怪物重新入场未绑定。
  4938 次绘制、32 条对白、64 次确认、2929 条移动记录一致；四份玩法／状态
  报告原始字节相同，见 `maze2-comparison.json`。尚未发生战斗请求。
- `render-linux2`：800×600 离屏实际绘制、远距离裁剪、恢复及缓存清理通过；
  音效仅验证真实播放／停止命令，`pcm_output=false`，没有伪造播放完成事件。
  这份 GPU 结果早于最新独立队列门控修正，不能代替该修正的复测。
- 最新五个独立特效源文件 Switch／Android ARM64 语法检查通过，
  见 `switch-syntax.json` 与 `android-arm64-syntax.json`。未生成 APK／NRO。

`render-linux2/comparison` 含未缩放图及绝对 RGB 差异图。该视角的特效仅影响
88 个像素、最大通道差13，证明存在实际输出，不能据此宣称原版视觉一致。

## 尚未验收

最新独立队列门控修正已在 Linux 重新构建并通过 GPU 合同；四份实际 RGBA
与先前结果逐字节相同，见 `switch-librw-test-20261110/nested-render-linux`，含未缩放并排
与绝对 RGB 差异图。受控迷宫夹具预设洞口状态，
Combat host 仍在真实请求处主动停止；它不证明正常 NewGame 全路线、可操作战斗、
第一章或 Switch 真机通过。下一项主线工作是怪物重新入场，再继续原脚本请求战斗。
