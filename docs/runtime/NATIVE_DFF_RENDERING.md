# librw 原生 DFF 生产资源所有者

2026-11-07。原始 CPK 角色、物件及阴影资源现默认由 NativeActorResource 持有
librw 公共 Clump::streamRead 产生的索引几何，而非逐绘制展开顶点再重建几何。
旧离线格式与显式合成测试仍走原桥接器；原包加载失败不会静默回退。
上层只使用 ActorRenderer 与数值/资源描述，不包含 librw/GL/平台窗口接口。
UI未迁移，Switch应用未构建，Apple构建/设备验证按用户安排延期。

## 数据与所有权

ActorDffSource 是不可变、可共享的原始成员字节、Skin到采样帧的映射，以及原始纹理名
到解码纹理索引的绑定。ReadOriginalActor保留该描述，读取全部原材质纹理后再处理隐藏
Atomic，符合流读取先加载材质的边界；纹理变体也通过绑定提供给原生加载器。
Actor中的展开数据仍供现有玩法、边界查询与CPU对照消费，本阶段没有替换这些消费者。
原始成员与解码数据仍会同时驻留；不是零复制方案，也不把整份CPK解压入内存。

原生所有者在独立纹理字典和有作用域的readCB中调用公共流读取器，复用已有纹理上传。
StreamMemory要求可写存储，因此仅在读取期间使用原成员的临时副本，不移除const限制。
读取结束恢复游戏资源准备后的采样状态及之前的纹理回调/字典；无需Python缓存文件。
Clump持有原几何/材质；每个有效Atomic的渲染Frame和HAnim由所有者负责，向共享根提交
游戏侧采样矩阵。非Skin物件用一个刚性骨骼连接其原始Atomic帧，仍消费同一数值接口。
资源替换先完整构建新所有者；纹理失败保持旧资源/像素，并恢复8类资源计数和全局回调。

实际提交按原版prepend Atomic顺序，再按原BinMesh顺序绘制。源draw索引只用于查询
游戏侧的可见性、颜色和MODULATE快照，不再决定GPU提交次序。每次材质/标志更新均恢复。
Mesh保留原始materialIndex；资源构建时一次性生成mesh到游戏draw的映射，逐帧不再搜索材质指针。
CPU烘焙姿态夹具必须使用同一原版Atomic顺序；其旧顺序造成的失败报告保留，未放宽阈值。

## GL3兼容边界

样本保留最多172个Skin/HAnim节点，但每份几何实际使用最多62个骨骼。
GL3按usedBones建立64槽以内的GPU映射，保留源Skin/HAnim、权重及原矩阵乘法表达式。
设备注册公共BinMesh插件。修复背景见第三方PAL4_PATCHES.md。

超过64个有效骨骼仍明确拒绝，需要独立验证分割策略；没有丢弃骨骼或静默缺失几何。
重复材质指针现在按保留的原BinMesh材质槽位绑定；不再按指针猜测槽位或拒绝别名。
受控别名DFF已验证读写顺序、分槽颜色/隐藏、状态恢复及生命周期；这不是全游戏资产验收。
原版动画数值差异、世界地面阴影投影、非空章节怪物组合与第一章验收仍未完成。

## 验证与证据

目录：H:/PAL4/artifacts/librw-original-targets-20261107/。

- native-owner-ordered-all-models/streams.jsonl：12份主模型、4份阴影模型均实际执行生产
  owner构建/绘制/释放，原payload、GPU索引/矩阵、mip链及8类计数断言全部通过。
- native-owner-ordered-actor-final/：11组原生GPU/烘焙CPU姿态对照，动态隐藏/材质恢复、
  3种无效姿态、超限拒绝及纹理失败回滚通过；阈值未放宽，明确断言native_dff已启用。
- native-owner-ordered-validation-final.json：22项GL3最终通过；原失败命令、报告及
  CPU夹具顺序修正原因保留，没有覆写成初次全绿。
- native-owner-ordered-shadow-comparison/：六个原版阶段RGB全同，未注入原版遮罩或节点矩阵。
- native-owner-ordered-q01-comparison/：原版/当前和之前输出的并排图及绝对RGB差异图。
  对同一原版第二次捕获的MAE为1.612317361111111/255，原整帧画面仍未验收。
- native-owner-ordered-linux-smoke/smoke.json：Linux实际菜单及新游戏至Q01/N01首句对白通过。
- android-native-owner-ordered-build.log：Android x86_64 APK构建通过；运行验收见本阶段
  Android证据。初始宿主gfxstream崩溃已记录，不能把构建成功当作运行通过。
- android-native-owner-audit.json及android-native-owner-context/verification.json：
  最终APK读回哈希相同，不含游戏资产/Windows二进制，包含librw许可证；同一Android
  进程到达Q01/N01首句对白，真实EGL 1→2重建后暂停像素/玩法状态不变，单步恰好一帧。
  接受的是37.2.13模拟器software图形模式、800×600、WHPX、禁音/无窗口环境。
  初始swiftshader宿主两次退出、转储栈线索及旧APK对照日志保留；未证明其完整根因。

所有图像比较均无配准，并附两帧相减图。Linux测试为静音800×600 offscreen，
没有主屏弹窗或焦点切换。上述测试不代表Switch/ARM64手机或Apple设备已通过。

## 材质别名后续验收

`material-slot-audit.json`汇总本轮证据：受控别名合同及22项既有合同、16份原始模型
通过；Q01与之前输出RGB全同，六张原版阴影阶段仍全同。受控颜色/隐藏变化也分别保存
并排图和绝对RGB差异图。Android重新构建/安装读回一致，实际Q01/N01及同PID EGL重建
再次通过，见`android-material-slot-context/verification.json`。Windows DLL/原资产均
未打入APK，UI未迁移，Switch应用未构建。此验收不等于Android上运行了受控别名夹具，
也不消除整帧画面、动画数值、地面阴影与完整主线的剩余边界。

原包环境现也使用独立的原生索引Clump所有者，保留原Frame/BinMesh和材质槽，接回
water与共享延迟队列；角色owner没有被替换成环境专门化。当前证据和边界见
[原生环境渲染](NATIVE_ENVIRONMENT_RENDERING.md)。此前1.6123为DDS和环境迁移前历史，
相同原版第二次捕获的当前整帧MAE是0.4278784722222222，仍未全同。
