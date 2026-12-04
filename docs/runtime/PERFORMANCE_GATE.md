# PC/Switch 配对性能门槛

Switch 当前目标 30 FPS，对应每帧 33.3333 ms。2026-11-11 用户将基础目标从60调整为30；
既有60FPS报告保留历史目标，新命令默认30，可用`--target-fps 60`复核原门槛。
性能预测和真机验收分别记录，
不把 PC 耗时乘一个通用倍数就宣称 Switch 达标。

## 测量与预测

1. 固定场景/对白节点、资源、800×600、MSAA、绘制/三角形数量，记录构建哈希。
2. PC 固定机器、后端、O2/LTO 配置，按阶段重复采样，使用稳态中位数。
3. 对每个不重叠阶段校准 `ratio = Switch_ms / PC_ms`。
4. 候选预测 `Switch_stage_ms = candidate_PC_ms * ratio`。
   未改动且尚无 PC 配对的部分保留实测 Switch 开销；发生修改则必须先补校准。
5. CPU 阶段相加后与 GPU 基线取较大者，仅作为近似帧时间。
   CPU/GPU 同步、时钟/温度、驱动差异和新调度方式会改变比例，仍须真机验收。

不得叠加父子计时：例如 game.advance 与 effects.advance，或 effects.advance 与
particles.simulate。GLES 软件渲染时间不能充当原版 PC GPU 时间。
缺少 PC 场景绘制配对时，不得把粒子更新比例套给 scene.draw 或 GPU。

## 工具与报告

```powershell
python tools/portable/performance_gate.py `
  --calibration H:/PAL4/artifacts/switch-60fps-20261104/calibration-before.json `
  --candidate H:/PAL4/artifacts/switch-60fps-20261104/candidate-pc.json `
  --output H:/PAL4/artifacts/switch-60fps-20261104/predicted-gate.json
python tools/portable/test_performance_gate.py
```

JSON schema 1：calibration 包含 identity、host_id、stages 中每项 pc_ms/switch_ms、
cpu_remainder_ms、gpu_ms、target_fps；candidate 包含相同 identity/host_id 和每项 PC 耗时。
identity 必须包括 scene、width、height、samples、draws、triangles、assets。
不匹配、缺项、非法数字和已知父子计时重叠会拒绝预测。
资产身份建议使用原始 CPK 哈希；旧有仅含版本/来源记录的校准须保留 provisional 标记。

输出结果：

- `pass`：加上不确定性后仍满足带裕量的预算，CLI 返回 0。
- `insufficient_margin`：名义预测在预算内，但裕量不足，CLI 返回 1。
- `over_budget`：名义预测超过指定帧预算（当前默认33.33 ms），CLI 返回 1。

默认不确定性 15%、预算裕量 10%，两者在校准 JSON 中显式配置。
所有结果都保留 hardware_validation_required；uncalibrated_stages 非空时标记 provisional。
不得把带余量的预测通过当作所有场景、所有设备或所有温度下稳定目标帧率的保证。

## 当前校准边界

2026-11-04 已有 Q01 粒子更新的 PC/Switch 配对：PC 约 0.8495 ms，
Switch 约 11.1157 ms，比值约 13.10。Switch 同节点其余帧开销约 10.3728 ms。
当前候选 PC 约 0.5517 ms，按旧比例名义预测约 17.60 ms / 56.8 FPS，尚未通过预测门槛。
这次改变了调用派发方式，比例可能改变；必须以新包的真机复测校准，不能把该估计改写为达标。
完整 PC scene.draw/GPU 的同节点配对采样仍缺失，工具明确记录，不能补造比例。

## 真机验收

使用相同原档90号Q01点；迷宫另用固定M01/1对白节点。先释放远程按键、取消排队步进
并恢复未暂停的时间，确认实际倍率为1。`RATE 8`设置按住X时的倍率，释放X后实际仍是1。
帧记录的 `simulation_frames` 必须为 1；快进、暂停和调试步进样本不用于目标帧率验收。
保留帧时间分位数、最长帧、绘制数量、GPU 时间、诊断序列化和丢失计时计数，
采样覆盖每两秒一次的诊断任务。正常 vsync 等待不得被误认为 CPU 工作，也不得
仅凭瞬时 FPS 或中位数忽略周期长帧。
