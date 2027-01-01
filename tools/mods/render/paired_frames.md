# 两端实机同机位复核

先在两个玩家分别调用 `visual.wait`。它返回该次实际提交的图像和状态，不能把抓屏、上一次的视图、异步 `status.json` 拼成一帧。必须使用同一个冻结版本中的两个玩家、同一版本的基础包、扩展包和同一份只读初始 DAT；在独立玩家目录保留应用后的锁与每次运行的原始输出。只在专用调试模拟器启用观察。

- Windows 运行器保存 `preview.json`（`lock` 为锁文件 SHA-256）、`private/save/0.dat`、`hits.jsonl`、`stderr.txt`、`samples.json`（按帧递增的 `[{"reply":原生响应},…]`，含最开始的 status 响应）。原始 `frame-<frame>.bmp` 与上述文件同目录。用隐藏窗口、测试屏幕、私有存档、`--test-game-seed 1 --test-combat-inputs` 进入预览；独立转镜用 `receiver_replay.py`，不要混用两套互斥的输入控制。
- Android 保存已挂载的 `last-session.json`、本次应用进程日志 `process.log` 和原生观察目录（含 `source.bmp`、`observation/receipt.json`、`observation/frame.png`）。`samples.json` 为按帧递增的观察记录列表，每项保留 `frame,scene,sceneSerial,sceneFrame,visual,image`，另记源 BMP 路径 `source`，对应的 `imageSha256,sourceSha256` 与挂载的 `lock`。根目录 `receipt.json` 由采集器在确认启动和结束锁一致后记录 `status="same-frame-captured"`、`lock`、`slot`（DAT SHA-256）、`mode`（query、raster、off）、`count`。
- 正式比较前先核对封存记录、两端启动参数和包身份。此工具在上述记录上检查锁、初始槽、场景/剧情、视角、角色位置、图像路径和摘要，单独解析本次进程的设备计数器。各档分别执行，输出使用不存在的文件。

~~~powershell
python -B paired_frames.py --pc $pcQuery --android $avdQuery --out $newReport --windows ray --mobile raster
~~~

`--windows`、`--mobile` 是期望实际路径，分别为 `ray`、`raster` 或 `off`。以第一对符合条件的视图做原始像素比较，不按画面相似度挑图，不拉伸。相机误差上限 0.0001，两端视口需等宽高比；图像大小不同不计算逐像素差异。动作相位、粒子和帧号不要求一致。结果不是视觉验收，更不是同一帧内每个像素都有光线追踪的证明。显存读数是设备局部堆采样量，缺少计数器时记 null。关闭效果还应独立确认挂载生效、过程日志非空、画面与原版相符。
