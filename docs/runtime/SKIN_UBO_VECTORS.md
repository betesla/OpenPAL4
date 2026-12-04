# GLES Skin UBO 向量表示修复

2026-11-08。Android 实际 N01 第4句已恢复跪姿。修复局限于 librw GL3 的
GLES UBO 表示：`skin.vert` 及生成的 `skin_gl.inc` 将 `mat3x4[64]` 改为
`vec4[192]`，显式组装 mat4 列，保留矩阵乘法顺序。C++ 上传仍为3072字节，
CPU HAnim、资源所有权、原CPK及游戏逻辑不改；普通非UBO路径不变。UI未迁移。

## 首个已观察分叉

实际环境为 OpenGL ES 3.0 SwiftShader 4.0.0.1。克隆实际绑定的顶点源码，
加入独立 transform feedback varying 后，旧表示的首个非整数样本为：

| 路径 | X | Y | Z |
| --- | ---: | ---: | ---: |
| Mesa旧表示 | -2.696252346 | 6.193871975 | 13.488487244 |
| Android旧表示 | -2.696251869 | 21.596105576 | 0.681554437 |
| Android新表示 | -2.696251869 | 6.193871975 | 13.488487244 |

旧路径Y/Z恰为未变换输入。保留矩阵UBO、仅改dot计算未修复；显式向量表示修复。
已删除失败候选的运行时代码，保留历史证据。此结果定位至该驱动上的非方阵UBO
执行边界，不声称已定位SwiftShader内部函数。非整数跨驱动X仍有ULP差异。

完整126次绘制的6996顶点、24120索引字节、96768个Skin UBO词及源码已采集。
输入与独立Mesa观察相同；divisor查询出现未解释异常，不将其用作因果或声称
全部GL状态相同。诊断克隆可能影响编译优化，记录 `instrumented_source: true`。
诊断程序不替换游戏program、不回填参考矩阵，普通帧不开启读回。

## 严格验证

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/gpu-vertex-20261108/`。

- 最终APK `android-final/` 安装读回一致；仅含Android动态库，无Windows DLL。
- `android-final-capture/` 实际场景跪姿，原始RGBA长度和设备SHA256验证通过。
- 64骨骼整数GPU oracle共256个binary32词逐位相同；同请求旧源码克隆反例128词
  不同。Mesa新旧表达式均256词相同。无epsilon。
- 原版相同时钟下，正式GLES章节133节点/1596矩阵数值词全部相同。
  Android新旧CPU姿态及126份调色板未改；不冒充两端动画时钟完全相同。
- Mesa生产新旧着色器800×600整帧RGBA零差异；诊断前后RGBA严格相同。
- 同PID EGL1→2后暂停状态/像素相同，重建后实际单步通过。
- 重编23项图形回归22通过；`chapter-resources` 历史117像素差仍在，未改基线。
- Switch GL3 skin实际编译器语法检查通过；未构建ELF/NRO，无实机结论。

`original-vs-android-final-pair.png` 左原版、右最终APK；配套
`original-vs-android-final-absolute-rgb-diff.png` 为未遮罩逐通道绝对差异。
两端动画/特效时钟未完全同步，图片只作视觉核查，不是同帧全场景验收。

早期独立探针的 `actor-bottom-up.rgba` 实为已翻转的top-down；现已更名
`actor-top-down.rgba`。早期重复翻转的PNG不作为原版场景验收；Android
UI之前的原始文件确为bottom-up，采集工具只翻转一次。

完整同帧原版场景、相机精度、生产阴影/其余世界消费者、第一章、ARM64手机与
Switch性能仍待验收。用户暂无Apple设备，Apple构建和实机验证暂缓。
