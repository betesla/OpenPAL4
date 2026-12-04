# 原始 DDS 的 librw GPU 存储（2026-11-07）

当前生产路径从原 CPK 读取 DDS 到内存，保留原 BC1/BC2/BC3 压缩块和声明的 mip
层，通过 librw 公共 Raster API 上传。无需离线转换、磁盘纹理缓存或原 Windows DLL。
本轮不迁移 UI，也不修改游戏材质规则。

## 模块与所有权

`portable::TextureBlocks` 只保存压缩类型及各层原始 top-down 字节，不含 GL 枚举或
平台句柄；`Texture::blocks` 共享不可变所有权，可用于上下文重建。既有 RGBA 投影
继续供 CPU 消费者和不支持压缩格式的平台使用。主动修改 `Texture::rgba` 的调用者
必须清除 `blocks`，避免上传旧压缩内容。

`pal4_dds_codec` 独立提供 DDS 解析与 `DecodeTextureBlockLevel`，不依赖场景玩法、
SDL 或 GL。`pal4_librw_texture` 仅链接该 codec；后端私有 `compressed_texture.cpp`
负责能力判断和 GPU 存储，上层接口不暴露平台 API。

支持 DXT、基底为至少 4×4 的二次幂且满足 librw 块步长约束时，使用公共
`allocateDXT`、Raster lock/unlock 与 `flipDXT`。翻转使用临时副本，原数据保持不变。
无能力或不满足尺寸约束时使用 RGBA；损坏块长度直接报错，不伪装成正常回退。

启用 mip 采样的原生压缩路径要求完整链。RGBA 回退保留声明的多层 mip，包括有效的
部分链；GL 最大层级和 librw 层数限制到已写入范围，避免暴露未初始化层。
alpha 元数据覆盖全部保留层。只有单层 DDS 却请求 mip 采样时，仍沿用既有自动生成
策略；该策略尚未完成原版逐项对照，不能称为原始 mip 等价。

## 证据与当前结果

本轮证据根目录：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

- `dds-production-integrated/`：生产 CreateTexture 上传的 85 份原 Q01 DDS，
  GPU 纹理读回与独立 D3D9 HAL 点采样输出 RGBA 全同。共 14,393,344 texel，
  样本均为 DXT5；按规范成员路径去重，早期 205 个重复叶名样本不计入。
- `dds-alpha-native-gl-vs-d3d9.json`：全部 65,536 个 alpha 端点组合、8 个索引，
  每项重复两次，共 1,048,576 texel 全同；另有 BC1 透明/不透明及 BC2 受控夹具。
- `dds-formats-native-comparison.json`：4 份格式夹具 RGBA 全同。
- `dds-production-integrated/policy.json`：能力回退、损坏数据/资源清理、完整与部分
  authored RGBA mip、原生完整 mip 链通过。
- `dds-cpu-contract.log`：CPU BC1/2/3、非整块尺寸、RGBA、mip alpha 与截断测试通过；
  Linux 动态依赖只有系统 C/C++/数学库，无 GL/SDL。
- `native-dds-integrated-regression/validation.json`：22 项合同通过；
  `native-dds-original-models/streams.jsonl`：16 份主模型/阴影资源通过；
  `native-dds-shadow-comparison/comparison.json`：六个原版阴影阶段 RGB 全同。
- `native-dds-linux-smoke/smoke.json`：实际菜单及新游戏到 Q01/N01 首句对白通过。
- `android-native-dds-package.json`、`android-native-dds-context/verification.json`：
  无资产 APK 安装读回一致，实际章节运行，同 PID EGL 1→2 后暂停像素与状态不变，
  重建后真实渲染恰好单步一帧；配套 pair 与 absolute-rgb-diff 图已保留。

85 份纹理的 GL 证据是 `glGetTexImage` 纹理读回，不是 GL 帧缓冲绘制；独立 Q01
实际场景绘制另行验证。与同一冻结原版 `compare-original-draws-71872-2.bmp`
对照的整帧 RGB MAE 从 1.612317361111111 降至 1.3633958333333336（0–255），
约降低 15.4%，仍不全同。见 `native-dds-q01-comparison/` 的并排图及绝对 RGB 差异图。

## 已排除路线与验收边界

bcdec CPU 解码与 D3D9 的 85 样本仅 1 份全同，最大通道差 7；直接换 librw CPU
解码器更差，最大差 47。简单四舍五入 alpha 公式也未通过穷举。失败证据保留，
本轮没有重写 GPU 解码算法或把诊断导出当运行资源。

当前通过范围为本机 Linux GL3/D3D9 和 x86_64 Android 模拟器；不外推所有资产、
驱动或 ARM64 手机。整帧、动画数值、生产地面阴影、非空怪物/战斗章节及完整第一章
仍未验收。Switch 应用编译/真机待用户要求或第一章门槛，Apple 构建与设备验证延期。
