# 原始世界材质名加载

## N02 原始名称中的空格

Q01/N02 与 N02Y 原 BSP 请求 `wujian-2b NEW`，Q01.cpk 中同目录原始成员
`wujian-2b NEW.dds` 确实存在。此前 ArenaSource::ComponentPath 的 ASCII
白名单排除了空格，在读取纹理之前就报 `invalid original arena member`。
现在保留名称中的空格，按原始字节交由现有 PackageReader 查找，不改名、不去空格。
路径的 `..`、绝对路径、重复分隔符、冒号和控制字符仍被拒绝。

活动 IDA 的 RW_TextureRead（0x75B570）直接把 `name` 交给查找和读取回调，
没有空格剔除。函数的全部 231 字节已与规范原版
I:/Games/original/PAL4.exe 对照相同，SHA256
9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3。
IDA 记录输入路径的当前磁盘文件不是该规范原版，验证依据是数据库输入身份和
函数实时字节对规范原版的比较。

## 名称空格修正阶段的资源验证

Q01、Q01Y、N01、N02、N02Y 均走实际 ArenaSource 原 CPK 加载成功；
加上原始 ZJM 菜单世界，共六份 BSP 的保留数据与匹配 SDK 逐字节一致。
验证包含原分区树、几何属性、三角形及 collision stream，不代表整帧视觉验收。
工具在 ../ports/tools/bsp_source_probe，证据目录：
H:/PAL4/artifacts/librw-q01-source-20261107/。

修正后 21 项 SDL 图形回归、Android x86_64/ARM64 编译及修改源文件的 Switch
纯语法检查通过。当前 SDL 遮罩与前轮 EGL 参考的 32 组比较一致，当前 SDL 的
6 组纹理阶段与独立 D3D9 参考一致。Q01 生产图像逐字节保持修改前基线，
实际原版 RGB MAE 仍为 1.6097159722；并排图与绝对 RGB 差异图已导出。
权威汇总：该目录的 integration-audit.json。未构建 Switch 应用 ELF/NRO，
未进行本轮 Android/Switch 真机验收。

## N03 缺失纹理的原版材质行为

上一阶段未验收的 N03/N03Y 已继续取证。原包完整成员清单中没有 `qiangbi`
文件。N03Y 的 `fz02` 虽在其他原目录存在，但其当前目录没有该资源。
原版 DDS 优先回调 0x66CAC0 在失败后转交先前读回调；默认及 mip 读取失败后
返回空。RW_TextureStreamRead（0x76FC10）跳过该纹理扩展并返回空；
RpMaterialStreamRead（0x782920）继续材质扩展读取并保留没有 texture 的材质，
没有因为该返回值销毁整个世界。上述函数及 TextureRead/DefaultRead 的实时
函数字节均已与规范原版比较相同。

匹配 SDK 实际加载原始 N03 BSP，令 `qiangbi` 的读取回调返回空：世界加载
成功，材质索引 8 的 texture 为空。这项验证只模拟指定的缺失读取，其他纹理
使用几何验证对象；它不是原版 N03 整帧图像验收。
N03Y 的两个缺失请求分别测试，其中 `fz02` 失败只作用于 N03Y，保留其他目录
的同名纹理。第一次未包含该范围条件的参考结果被实际材质对照检出，失败报告
保留为 comparison-before-fz02-fixture.json；最终八份材质绑定均无差异。

跨平台 BSP 的 diffuse 解析回调现允许返回 optional 空值，实际 draw 保留
材质和几何并使用 diffuse=-1；没有创建替代纹理或替换名称。ArenaSource 将
原 CPK 查无文件与已有文件解码失败分开，后者继续抛出错误。DFF 等尚未在此
验收的严格调用者仍经 ReadOriginalTexture 包装器处理。
解码失败报错是既有主机输入策略，本轮没有断言损坏图像输入与原版错误行为等价；
完整图像格式覆盖和原版字典/文件搜索范围也不由这项缺失资源测试证明。

单元测试覆盖有/无 diffuse 和解码异常传递。真实 CPK 探针现能加载 Q01 包内
全部七个 BSP，另保留 ZJM 3D 世界；它输出实际 draw 的材质纹理存在性，供
匹配 SDK 对照。当前轮证据目录：
H:/PAL4/artifacts/librw-missing-world-texture-20261107/。

最终验证：八份 BSP 的保留结构逐字节一致，实际绘制使用的 1273 个材质条目
的纹理存在性与指定缺失条件下的匹配 SDK 一致。N03/N03Y 完整资源准备和
librw GPU 绘制诊断通过；诊断借用 Q01 相机输入，没有宣称原版 N03 视角验收。
21 项 SDL 回归、SDL/EGL 遮罩 32 组、独立 D3D9 纹理阶段 12 组、Linux
菜单/新游戏烟测、Android 两架构编译与 Switch 43 源纯语法检查通过。
Q01 生产输出逐字节未变，原版 RGB MAE 仍为 1.6097159722。汇总见该目录
integration-audit.json。未构建应用 ELF/NRO；原版阴影和整帧验收仍未完成。

这些修正处理原包名称和缺失资源在材质装载中的传递，未实现阴影查询算法。
BOX 地面投影扩展仍待此前提案确认。UI 不在本任务迁移范围内。
