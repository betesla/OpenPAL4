# 环境包围球、Frame类型与入队距离输入

后续2026-11-08复核发现，环境之外的Actor距离路径仍保留旧点变换分组，现已统一
到同一已验证接口。原指令及实际消费者的失败/修复证据见[角色距离点变换](ACTOR_DISTANCE_POINTS.md)。

2026-11-07，接续 [原8449分类](GEOMETRY_ALPHA.md)。本轮没有迁移UI。

## 定位到的实际差异

原Q01环境3767个Atomic中，librw默认加法分组计算的1531个世界中心与原版当前SSE
路径不同：clip1524、clipNA1、water6。原始局部球和LTM相同；用既有已验证SSE
分组计算中心后，3767个中心与原进程缓存全同。另有clip882..885四个非均匀缩放
物件，librw原缓存保留局部半径，而原版扩大世界半径。

首次接线还发现54个clip Frame在librw为部分类型标志1，原版为0；两个值本轮均走
非正交缩放分支，所以球仍相同，但不能忽略该描述差异。原FrameList读取器使用
0.01 normal/orthogonal容差、determinant>=0.99，并只保留完整正交类型3或0，
不保留部分类型或流中matflag。现以 `LIBRW_PAL4_FRAME_FLAGS` 选择该策略，沿用
librw现有FrameList读取和公开Matrix::optimize；非PAL4构建保持原默认策略。

## 实现边界

数学兼容模块新增纯数值 `rw_math::TransformSphere`，复用已有TransformPoint、
PC24平方长度、表sqrt与舍入；类型3保留半径，其他类型按最大轴长度放大半径。
该项属于用户已允许的必要数学接口兼容范围；没有重建SDK Atomic、插件布局、
缓存失效、插值或生命周期私有函数，也不链接Win32 SDK到移动目标。

NativeSceneResource从实际librw Clump/Frame/Geometry保留原局部球、LTM及类型标志，
构建静态环境自身的派生世界球，供Camera::frustumTestSphere和共享游戏距离平方
键使用。对象/Frame/Geometry/管线和GPU绘制仍由librw负责。不能注入原版缓存值
或从诊断golden生成运行资源。动态角色包围球/动画是另外的调用链，本轮不替换。
环境CPU状态重绑定同时核对类型标志，EGL重建不忽略该输入。

## 原版与独立SDK证据

根目录：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

- `environment-bounds-ida.json`、`environment-bounds-exe-audit.json`：77F950、
  65FCF0、817A10的指令字节与指定PAL4.exe全同。77F950/817A10属于已匹配SDK，
  仅核对公共行为，没有复制其私有对象实现。
- `environment-queue-point-observation.json`：记录全部原球缓存及旧/SSE中心差异。
  原进程新request9零帧回执仍held、completed/granted为1，没有推进游戏。
- `rw_sphere_probe` 使用匹配SDK的公开RpAtomicGetWorldBoundingSphere作为独立
  oracle，隐藏辅助窗口位于副屏，不显示/激活。输入3767个实际球及1024组固定随机
  缩放/剪切/类型标志组合，4791例、19164个输出分量。
- `environment-sphere-sdk-original.json`：SDK生成的3767个实际球与原进程全同。
- `environment-sphere-final-cpu.log`：移植数学模块4791例全部逐位通过；golden仅在
  测试中显式传入，不作为游戏资产或运行时缓存。
- `environment-bounds-original-final-comparison.json`：实际原生clip3646个球及
  Frame类型标志均逐位一致，305个几何候选、284个实际绘制候选的碰撞/材质仍一致。
  早期54个标志差异保留在旧comparison文件中，不冒充最终通过。
- `environment-bounds-production/`：固定原版相机/姿态，无配准；当前Q01整帧与
  上一检查点逐字节相同，RGB MAE仍0.3509784722，没有宣称画面误差降低。
- `environment-bounds-regression/`：23项通过；10份原环境资源、替换回滚与延迟
  释放、既有透明分支合同通过；`environment-bounds-shadow-comparison/`六阶段
  RGB仍全同，无原版mask或HAnim矩阵注入。图像比较均有配对和绝对RGB相减图。
- `android-environment-bounds-package.json`：构建APK与实际安装读回哈希一致，
  不含游戏资产或原Windows二进制，保留librw许可。实际菜单新游戏进入Q01/N01。
- `android-environment-bounds-context/verification.json`：同PID EGL1→2，暂停状态
  与恢复像素完全一致，重建renderer成功单步；不是原版固定视角验收。
- `switch-environment-bounds-syntax/audit.json`：数学/Frame及相关17个源通过纯
  语法检查，未请求或生成应用ELF/NRO，不代表Switch链接/真机GPU通过。

本轮源码哈希与证据汇总：`environment-bounds-integration-audit.json`。
既有数学适配器复用当前配置的librw公开矩阵接口，其GL3合同有SDL传递链接依赖；
不能将该合同称为完全无SDL的独立二进制。上层数值接口仍只有标准C++类型，
没有引入SDL/GL、窗口或SDK对象类型。

## 尚未验收

球与距离输入一致不能替代原版每帧完整入队集合、同距排序和回调顺序的观察。
四个历史材质状态、arena sequence/角色完整阶段、地面阴影投影、动画、非空战斗
及完整第一章继续开放。Apple验证按用户安排延期；本轮不构建Switch应用。

后续已取得原版真实队列，确认环境候选及键全同，但因遍历输入不同有10处回调
顺序差异，见 [ENVIRONMENT_QUEUE_OBSERVATION.md](ENVIRONMENT_QUEUE_OBSERVATION.md)。
旧“尚未观察”已升级为明确的未通过项，不修改本文件的球体限定验收。
