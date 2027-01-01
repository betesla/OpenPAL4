# VK 演出服务样例（S5.3 / S5.4）

`demo.presentation` 是纯资源扩展。按 S1 的 `tools/mods/build.py` 构建并验证作者签名，在以 `pal4.base` 为基础的配置中启用。宿主从生效配置的 `presentation/services` 读取选定资源，不从存档、工作目录或未签名脚本寻找路径。关闭扩展后，重新加载基础包的 [presentation.txt](../combat/pal4.base/content/presentation.txt)。VK 章节入口会拒绝没有演出策略的旧配置；独立世界不经过章节入口。

### S8 默认策略及替换

基础包沿用原设备的输入：只在影片期间消费 Escape 跳过事件，不为玩家新建快捷键。其余输入交还原宿主，
字幕、对白和战斗倍率均为 100%，探索镜头的水平/垂直比例均为 100%，不反转俯仰或滚轮。
pauseOnBlur=off 让平台保留焦点策略；on 由当前方案在失焦时暂停演出和模拟，后台不补帧。
这组演出资源不改写玩家的键位或音量设置。

* yawPercent、pitchPercent 取 0–400，invertPitch、invertWheel 取 on/off。在原设备入口校验可控制性并合并输入后，
  仅对探索镜头生效，不修改其他状态的剧情镜头、选中领队或地图位置。
* stepMs 为固定及单步毫秒数，必须在 1 至 sliceMs 内；sliceMs 为单步上限 5–50；
  maxFrameMs 在 sliceMs 至 150 内；fastSteps 为 1–10。基础值 17/50/150/10，
  第三方示例 17/40/120/10。物理帧的多步切分仍使用一份 PlanFrameSteps 实现。
  快进步数不改变网络或媒体设备时钟；平台仍负责实际视频播放和解码。
* 对照：运行 `pal4_presentation_tests tools/mods/services/demo.presentation/content/services.txt <新输出目录> tools/mods/combat/pal4.base/content/presentation.txt`。它使用文本夹具与真实帧切分器比较基础值、第三方值和释放后的恢复；不代替最终签名包安装及设备实测。
* 签名对照：用 catalog.py 创建新的组合后运行 `python -B tools/mods/services/verify_presentation.py --host <pal4_mod.exe> --root <组合目录>/four`。在同一宿主进程启用基础、启用第三方、关闭第三方，逐次验证资源实际来源及 SHA-256，最后检查基础锁也完全恢复。

### 第三方示例

- `bind=场景 控件 手势 动作`，例如 `bind=scene F8 tap capture`。F8 在探索截图、战斗切换倍速；F10 在探索切换连续逐帧 BMP 录制、战斗截图。录制会持续占用磁盘，再按一次 F10 停止。F6 暂停/恢复、F7 单步。对白 Esc 短按催字，持续 400 ms 进入快进，松开和场景切换都会撤销，不再触发短按；影片 Esc 跳过。未绑定的键交还原宿主。
- `holdMs` 范围 100–5000；`textPercent` 范围 25–800，`combatPercent` 范围 25–1000；`dialoguePercent` 0–100。默认示例为 4 倍文字、2 倍战斗、70% 对白。后台失焦只影响暂态，音乐、原始音量和显式静音不被写回。`font` 为有序回退 ID，是否覆盖字符由字体宿主查询。
- `capture=final` 含 UI；`scene` 向图形宿主请求保留场景帧。每个导出器占用单独的 `take-N` 文件夹。内置 BMP；PNG/JPEG 只有宿主提供编码器时才允许。仅支持逐帧图像序列，不声称已编码带声音的视频。
- 冲突不是“最后一个生效”：按上下文列出 `Occupants`，没有明确解决时不会触发同一手势的两个动作。宿主可通过 `Rebind` 修改可重绑项。对话、影片等上下文不回落到探索绑定。
- `Canvas` 的投影和反投影使用相同逻辑视口。`Navigation` 只接受宿主提供的真实可走路径；新的不可达请求也会取消旧路。`ProjectTurns` 使用现有 `NativeCombatSequence` 帧快照，不查询三人固定数组。
- 台词选择先比对任务、人物、语言与台词 ID；只有无 ID 时才使用规范化文本。媒体按代次和操作号只交付一次结束，跳过、失败、取消分别标记。选择硬件/软件的能力契约与平台实际解码验证分开。

`presentation_tests <services.txt> <输出目录>` 是便携契约测试：X01/X02 的冲突与手势，X08 的场上快照，X09 的分域时钟，以及 BMP 文件、台词优先顺序、8,777,826,973 字节逻辑流的尾部寻址、A/V 同步策略与完成回执。流测试使用限长读取回调，不分配同体积文件；不等于 HEVC 硬解或外设实测。
