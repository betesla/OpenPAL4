# 道安澜 · 高清过场离线移植

原署名：道安澜，高清素材由「今天我练出腹肌了吗」制作。以下两个 0.1.0 版本各有 14 段。**不附片源、不下载、不加载旧 DLL**，只有拥有本机原作者包时才能生成对应 VK 工程。不能用原版过场或测试包冒充高清版。

|ID|作者包|处理|
|---|---|---|
|daoanlan.900pvideos|[900P](https://gitee.com/asdsay/pal4_videos_mod/tree/master/900P) · 2,608,249,464 字节|Bink 1 原流，1200×900 或 1600×900。按作者要求启用 pal4plus.graphics ≥1.3.0（1.x），游戏“显示”页过场选“保持完整画面”，即 bink_scaling_mode=fit。|
|daoanlan.mp4pilot|[4K](https://gitee.com/asdsay/pal4_videos_mod/tree/master/4K) · 8,777,826,954 字节|4096×3072 或 4096×2304，30fps HEVC/AAC，原片不重编码。对方版本显式互斥。|

## 本机转换

从源码树根执行（Python 3.11+、cryptography）：

~~~text
python -B tools/mods/library/converters/cutscenes.py convert --id daoanlan.900pvideos --source <本机已安装版本目录或原始ZIP> --out <私有输出根> --catalog <已保存更新清单目录>
python -B tools/mods/library/converters/cutscenes.py convert --id daoanlan.mp4pilot --source <另一个完整本机包> --out <同一私有输出根> --catalog <已保存更新清单目录>
python -B tools/mods/library/tests/cutscene_import.py --out <私有输出根> --catalog <已保存更新清单目录>
~~~

`--catalog` 可选（复验脚本必需），文件名 `<id>.feed.json` 和 `<id>.feed.sig`；仅本地验证。包版号、发布者公钥、大小和 ZIP 摘要固定，原 ZIP 先做整包比对。已安装目录无 ZIP 时只按签名后的 mod.json、mod.sig 核验每个声明文件，不声称完成 ZIP 哈希验证。仅输出媒体，检查 Bink 声音轨、MP4 数据引用/视频轨/时基/尺寸/音频 sample entry；非媒体成员只核摘要。文件名与明确别名优先，绝不按枚举顺序和大小猜名。遇到歧义，依据本机已验证的作者映射传入 `--map` JSON 对象：键为 14 个原版请求文件名（含 .bik），值是对应的完整已签名包内路径，必须一一对应。

原版请求名：`1A END2 PAL4A 1L 2L 5M 9K 10L 12F 14O 14S 17D END1 PAL4B`。每个资源输出 `media/movie/<小写请求>.bik`，引用同包 `stream/movies/<独立文件>`。每块 4 MiB，按 SHA256 复用；顺序输入一次产生内容块，容器检查从块按需取头，不导出解压副本。空间按未复用的原片总大小预计，不是小型描述文件的大小。成功后才写入 `projects/<id>/mod.json`；`<id>.audit.json` 保留来源、实际别名、逐文件摘要、帧率、尺寸与格式。已有输出不直接覆盖。

按普通 VK 离线工程使用自己的本地密钥签包，安装时携带同级 `store`，不要把素材、私钥、测试包或原作者的旧二进制发布。仅启用其中一作；停用后恢复原版。播放器不会把任何路径或 URL 交给外部工具。安卓 API 28+ 首选系统 MediaCodec，兼容 HEVC 解码与可读 YUV 输出才有效；较旧设备或启动失败时检查已编入的 FFmpeg MOV / HEVC / AAC，再无能力回退原版。4K 受设备编解码能力、RGBA 上传带宽和存储空间影响；不保证硬件加速。中途出错不从头重播。

## 无高清素材时的独立复验

`python -B tools/mods/library/converters/cutscenes.py probe --gamedata <本机原版gamedata> --out <私有测试根> [--mp4 <自有影片>]`。仅按 Bink 容器标记读取原版 VideoA/VideoB 两个未压缩 CPK 的 14 处头/尾，默认取 1A.bik 完成真实跨块流包测试。可选 MP4 只读元数据，既不复制也不计入测试包。输出 ID 固定 local.movie_stream_probe，不会生成作者工程。复验脚本核对完整 SHA、跨块读、EOF 和损坏拒绝。

独立 C++ 首帧测试 `game/tests/mods/movie_stream_probe.cpp` 运行参数：`<已签包> <trust.json> <store> <原版VideoA.cpk> 1a.bik`。对加载后的资源撤销注册，再要求解码器读到原先锁定的音视频首帧。整机还需对片头、触发型剧情影片、配音结局、跳过、切后台恢复及失效资源回退逐项验证。
