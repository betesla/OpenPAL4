# NPC 资源模式与提交阶段修正

2026-11-08。正式SceneNpcs此前遗漏资源+0x18的加载模式，零初始化把普通NPC误当成
世界提交对象。这与原版不符。本轮恢复原加载参数1，让同一原生Clump/root/动画资源
在显式角色阶段提交，取消错误的世界成员；不恢复绘制时根/骨骼矩阵覆盖。

## 原版证据

活动IDA、磁盘原PAL4.exe及运行中的原版进程，43C960、437FA0、4427C0、51BC60、
51CAA0五个完整函数的字节全部相同。另核对43C650调用者与665CC0资源加载函数：
普通场景NPC调用链传入mode1并写入+0x18。原43C650与动态创建调用者5D3CF5均可见
常量1；当前修复没有重写这些函数或RenderWare私有库代码。

原版N01进程100276实际MN001：mode1、loaded1、active1；Q01进程71872实际四个
MN001..MN004均mode1、loaded1、active0。所有字段重复读取一致。通过原SDK
RpWorldAddClump代码的插件偏移来源953E7C，读得当前实际偏移44；五个原Clump的
真实World字段均为0。不能仅凭“有原生资源包装”就认定已经进入世界。

原51BB00/51BC60及51CAA0只在对象+0x18为0时AddClump；667510则在该字段非0时
走显式/视锥绘制分支。+0x18是资源提交模式，不是第二Clump指针（后者在+0x30）。
怪物同样不能一律强制加入世界。原版观察完全只读，未发输入、帧额度或调用getter。

## 实现

- SceneNpcState保存resource_mode，正式SceneNpcs默认1，写入真实共享回调读取的
  BaseObjectState。mode0保留为显式调用者分支，当前只有受控世界资源测试指定0。
- Drawable按原模式区分是否需要世界成员。mode1显隐仍执行原共享Leave/Enter链，
  但不会凭空AddClump；动画、移动、碰撞和其它已有注册标志保持各自规则。
- Camera begin之前仍准备同一资源的外观。DrawWorld只处理有真实世界句柄的资源；
  NPC角色阶段调用DrawPreparedNpc提交mode1资源，借用同一几何队列。
- 新入口要求实际绑定资源、准备完成及正确帧阶段，拒绝世界资源双提交和同帧再次
  显式提交；不允许SetFrames/SetInstanceMatrix覆盖原生生产者。
- 退休/恢复继续使用已有Actor/章节/全局Frame检查点。mode1恢复时保持零世界句柄，
  不重放可见性、根事件或动作；CPU对象、播放器及任务身份不变。

接口只依赖portable类型，未加入平台图形API；UI没有迁移。

## 验证范围与历史结论更正

`pal4_npc_world_resources GAMEDATA N01|Q01 NEW_OUTPUT direct-mode`验证原加载模式1。
不加末尾参数的测试明确指定mode0，只验证世界资源分支，不再作为普通原NPC的
世界成员证据。两模式各在N01/Q01完成显隐、移动、部分候选失败/重试、两个新Engine、
隐藏恢复及恢复后继续动作，资源/全局Frame/CPU任务和前后RGBA均保持相同。
图像均附并排和绝对RGB差异图，模式标识写入verification.json。

旧NPC_WORLD_RESOURCES.md中“正式NPC经世界遍历提交”的概括撤回；资源/根/动画的
所有权及生命周期合同仍有效，mode0球值/世界关联的SDK结果仍只证明受控mode0边界。
本轮修正的是加载模式与提交阶段，不单凭它宣称完整NPC视锥、RenderClump副作用、
碰撞回调、AI、原EXE同帧整图或第一章已验收。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/npc-resource-mode-20261108/`。
原版函数字节、重复内存字段和实际World字段分别在original-proof.json、
original-q01-npcs.json、original-npc-world-membership.json。最后的平台执行、
源码与图像索引以production-audit.json为准。Switch不构建NRO，Apple环境暂缓。

## 本轮执行结果

- CPU相关合同21项通过；N01/Q01的mode1正式模式与mode0受控分支共4组资源测试通过。
  10组可见/隐藏及实际ChapterHost恢复图像均逐字节一致，附绝对RGB差异图。
- GL3图形合同22/23通过。唯一失败仍为历史chapter-resources的117像素差异；
  environment、scene-actor、combined三张当前RGBA与上一轮生产结果逐字节一致。
  没有放宽门槛，也没有恢复旧的即时玩家提交路径。
- Android x86_64模拟器安装读回一致，经正式菜单与原CSB推进至第4次对白；
  实际MN001为mode1、world0、drawable1。EGL上下文1→2后CPU/NPC状态及RGBA一致，
  恢复后的真实渲染器单步通过。这不是ARM64真机或洞穴怪物的正向验收。
- Linux实际pal4-test的800×600静音离屏主菜单及45秒新游戏冒烟通过，GL错误0；
  ldd没有缺失库或Windows DLL依赖。此运行仅证明启动/场景路径，不作性能验收。
- Switch生产源文件7项语法检查通过；未生成ELF/NRO或进行真机运行。用户当前没有
  Apple构建环境，macOS/iOS编译与设备验收暂缓。

原PC持帧与Android稳定机位整图也已输出并排及无掩码、无配准的绝对RGB差异图。
800×600中242288个像素存在RGB差异（最大通道差255）；这是跨平台当前画面的
诊断记录，不是本轮修复前后回归，也不代表整图通过。尚需分别追踪摄像机精度、
材质/采样、阴影及其它真实消费者，不能凭肉眼接近宣布原版等价。
