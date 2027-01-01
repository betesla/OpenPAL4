# 实际捕获帧的 GPU 遮挡归因

`frame_audit.py` 是离线工具（Python 3.10+ 与 Pillow）。读取 [paired_frames](paired_frames.md) 的同批原始资料，不启动游戏，也不需要 SDK、设备连接、固定盘符或专用服装。每端独立归因，不能用一端的物体证据给另一端背书。配对同机位、同槽比较仍使用 `paired_frames.py`。

**先保留真实输入。** 使用支持 directional 审计的玩家和签名组合，开启计数，发出原生 `visual.wait`，再留足帧数等 GPU fence 退休。保留实际 profile.lock、已验证签包中提取的 DFF（非压缩包本身）及同一玩家进程的完整日志。不要拼接多次实验。PC 的 stderr.txt 和 Android 的 process.log 须在采集根下；不能单独传一个同帧号的日志替换。Android 日志使用 logcat 的 epoch 格式并按实际 PID 采集。Android 样本的 source、image 和原始 observation/receipt.json 的 image 必须是采集根内的原路径；可携的采集器可直接使用相对采集根的路径，不能用符号链接或移动后自动猜测外部绝对路径。

## 命令

一次采集只封存一次，使用新路径，保留标准输出的 SHA-256 到独立实验记录。示例变量均由调用方提供；使用同一份真实 profile.lock。

~~~powershell
python -B test_frame_audit.py
$inputs=@('--platform','pc','--captures',$captureDir,'--index',$indexFile,'--lock',$profileLock)
python -B frame_audit.py seal @inputs
# 以下摘要来自前一步可信记录，勿从待核目录重新推导
$check=@('--index-sha',$recordedHash,'--dff',$originalDff,'--kind','sun')
python -B frame_audit.py verify @inputs @check --expect raster --out $report
# 候选不唯一时，先读上一份报告，依据模型摆位独立核对世界边界，再给出选择器
python -B frame_audit.py verify @inputs @check --expect raster --out $otherReport --atomic 0 --triangles 12 --bounds="$worldBounds" --tolerance 0.001
~~~

- 每个文件仅创建一次；输出目录事先创建。Android 用 `--platform android` 单独封存。可额外给出 `--serial N --frame M`（两者同时给出）检查唯一指定帧。只有退出码 0 且报告中 `attributed=true` 才表示选择器在实际捕获帧中有归因。退出非零时可能仍有诊断报告，应查看 `frames[].status` 和 `candidates`；不要把有文件或仅看到 GPU 计数当作通过。
- `--expect hardware` 要求请求 query 且实际 shader 为 rayQueryEXT，映射成功且逐列核账；`raster` 只接受明确请求 raster 的软件路径；`fallback` 只接受请求 query 实际执行 raster。后两者仅说明栅格精确三角路径，**不**是硬件光追。硬件 shader 已执行但 `range-limit` 或其他对象映射不可用时记 unavailable，不等同回落。硬件与栅格混合的运行只能在按明确帧键核查时分别声明结果。
- `--kind sun|points|bounce`。硬件 bounce 的 `--lane 0..3` 分别为反射、间接、二次可见性、二次点光，其余情况仅 0。栅格逐 hull 只报告聚合 exactHits，不假定四列。物体选择器为 DFF 字节的 FNV64，可再指定 atomic、实际接受的三角数和世界框 `--bounds="x0,y0,z0:x1,y1,z1"`。坐标负值使用等号。逐坐标绝对容差须考虑日志输出精度。
- 默认检查选中种类的全部实际捕获帧。按 (sceneSerial,frame,kind) 关联，拒绝缺失/重复、错误提交、伪造顺序和重复原图。GPU 结果可乱序退休；同一提交的普通计数行须紧接对应 audit-frame（忽略其它非报告日志），且类型与实际 shader 一致。旧 query 协议最多 8 段，仅带 `rangeLimit=512` 的扩容协议可用 512；核对 actorPrefix、连续不重叠分区、总三角数及含 static/unmapped 在内的四列逐通道总数。栅格要求实际 hull 数及完整编号、总数不超过 128 三角且命中计数与总表一致。
- 每帧先列出该散列的所有实例，含零命中实例，再用选择器消歧。不能因一件命中、另一件未命中就推断身份。帧内索引不会当作跨帧稳定 ID。至少有一帧唯一非零命中，且所选帧没有歧义、不可用或路径不符才通过。允许物件未出场 (absent) 或入场后 0 命中 (zero)，不把这些帧算入正例。需逐帧均命中时分别指定帧。
- 封存绑定采集资料、原始 BMP SHA、尺寸、锁、PC 打开记录与代次，或 Android 会话、PID、源图/PNG 摘要与逐像素一致性。只接受 24/32 位未压缩 RGB 或标准 SDL BGRA V4 BMP。**旧 PC 采集格式没有拍摄时的签名或原图摘要，首次封存只确立当前字节，不能证明封存之前未被修改。** 物件报告包含输入 DFF 的 SHA-256 和 FNV64，仍需独立验证其来自活动签包；FNV 不是防碰撞身份。遮挡命中不是最近物件证明、像素贡献证明、动画同步证明或性能测试。
