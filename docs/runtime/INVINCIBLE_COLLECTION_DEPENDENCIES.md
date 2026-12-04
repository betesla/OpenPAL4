# 原始无敌特效的集合粒子接线缺口

2026-11-05 wave18复核：Linux和Android的原始`INVINCIBLE.eft`合同仍失败，
错误为`particle collection path is not bound`。CPK读取与EFT解析已经成功，失败发生在
`EffectParticle::InitializeResource`的集合模式门禁；不是缺文件、解压缓存或纹理搜索失败。
本次仅复核接线，没有删除门禁或将集合发射器改为PTank。

## 原始资源和实际调用链

原`effect.cpk`成员`script\INVINCIBLE.eft`的SHA256为
`807599cd0e912d95c199167d6b48ded194330f0ae3daf3cd07abc138babf8860`。
ObjectList顺序为`lz2,lz3`，TaskList引用顺序为`1,0`，两任务均为无限ShowobjTask。
`lz2`是10元素的billboard集合，纹理`HY\113.png`；`lz3`是15容量的普通PTank，
纹理`HY\64.1.png`。不能以只播放第二发射器证明整个特效通过。

原配置`6129B0`将资源`+124`置1，再进入共享`ParticleVisualObject::InitializeCollection`
（`646180`）。每个容量槽必须拥有实际`EffectVisualObject`、frame和`GeoPlaneObject`
（`648370`）的四顶点／两三角形几何、材质及纹理；生命周期通过共享初始化、关闭与析构。
Windows原生适配器已有这条消费者链，不能把其x86 SDK对象布局搬到移动端。

`RtkPrtStdAtomicControl::Advance`从所属effect system的`+48`读取实际相机上下文，
传入共享粒子Update。集合发射、模拟、RenderCollection依序修改对应实际visual的
位置、颜色、尺寸和旋转，然后`EffectVisualObject::Update`的`642CA0`路径读取相机frame，
生成原billboard朝向。原始`lz2`的Strip为0，这条相机路径不可省略。

## 最窄的生产依赖

1. **集合visual与quad所有者。** 当前移动端`InitializeFromAsset/Object`、
   `SetElementEnabled`、`DeinitializeElement`等尚未实现。应适配已有共享
   EffectVisualObject／GeoPlane逻辑，输出实际变换后的顶点、UV、三角形和材质，
   并通过现有GPU消费者绘制。现有PTank Snapshot和通用相机quad不是集合几何的替代品。
2. **推进时的相机借用。** 当前`EffectParticle`的system+48固定为0，UpdateState仅接受0；
   EffectPlayback／EffectDialog／EffectSequence的创建、复用、预推进及active/pending
   更新尚未传递实际相机owner。只在GPU绘制时提供VP矩阵太晚；必须先补这条生命周期，
   再允许集合初始化和逐帧更新。切场时先停用／释放借用者，再销毁相机。
3. **匹配数学边界。** 用户已批准限定跨平台RenderWare数学兼容模块，Length／Normalize
   正在独立取证和逐位验证；这是对旧“等待许可”的更新，不等于该依赖已经可用。
   集合朝向还涉及实际frame矩阵、逆矩阵、组合、向量变换和flags，须逐项核对，
   不能用单位矩阵、近似归一化或仅缩放最终结果补齐。

因此，当前不能仅修改`EffectParticle`单文件或删除guard就使原始资源合同有效通过。
模块接线需要主线相机owner协调；本专题没有新增未绑定的camera facade或空回调。

## 验证边界与后续合同

共享游戏函数归属复核`642900/642B50/644780/6129B0`均为`OWNERSHIP_REVIEW_REQUIRED`；
复用现有游戏实现，不据此把第三方库函数改为游戏代码。证据对应原EXE导出
`I:/PAL4/projects/pal4_re/launch.exe.c`，本次未新增live IDA逐指令验收声明。

验收须覆盖原CPK成员／纹理输入哈希、两对象和任务顺序、实际四边形创建与变换、
随机调用顺序、生命周期资源计数、预推进与相机更新，随后提供PC原版／Android并排图和
绝对RGB差异图。独立明确相机夹具通过与ChapterHost实际相机通过分别记录。

资源转储、历史函数与原生适配器审计在
`H:/PAL4/artifacts/android-mainline-wave14/INVINCIBLE_COLLECTION_DEPENDENCIES.md`；
本批双平台原资源失败记录在
`H:/PAL4/artifacts/android-mainline-wave18/host-invincibility-original.log`和
`H:/PAL4/artifacts/android-mainline-wave18/android-invincibility-original.log`。
