# 怪物离场碰撞状态所有权

2026-11-08。原版`scriptOnRemove5`（0x51CB70）在清理相机后调用
`GameObject_GetProperty`（0x444220），后者通过实际`+0x564`成员的虚表清理绑定。
本轮活动IDA、磁盘原EXE及运行中原EXE的两个完整函数字节完全相同，证据位于
`H:/PAL4/artifacts/librw-original-targets-20261107/monster-collision-owner-20261108/original-proof.json`。
原版进程只读，未发送输入、帧额度或执行游戏函数。

此前MonsterSceneLifecycle复制公开状态中的CollisionActor、清理该副本再写回。
但MonsterBaseMotion的SurfaceMotion仍拥有另一份实际运动状态；后续Stop、运动
更新或关闭时会重新发布旧绑定。仅观察离场后的公开图像，无法发现这一所有权错误。

现在离场调用MonsterBaseMotion::ClearCollisionBinding，经SurfaceMotion调用已有
CollisionActor::ClearBinding，再由原运动所有者发布。保留相机清理在前的原顺序，
不销毁路径分配、动画、根节点或原对象；原关闭顺序继续负责这些资源。入口拒绝
已关闭、失败、重入、失去资源所有权及CollisionActor图像被外部覆盖的情况。
没有引入平台渲染接口、第二套碰撞算法或UI迁移。

CPU合同覆盖外部覆盖拒绝、清理后Stop保持全40词、重复清理及关闭后拒绝。
实际原CPK M01生命周期合同以运动所有者产生的真实图像为输入，保持淡出精确边界、
晚到相机资源错误和重试检查，并验证离场清理后Stop不复活旧绑定。删除该测试中
直接覆盖拥有者CollisionActor的伪造输入，改为验证真实成员的完整清理结果。
原CPK碰撞/生命周期合同在GL3验证工程复用同一测试源，避免另写一套测试逻辑。

此修复只关闭离场时状态脱节问题。普通怪物mode1不等于需要加入世界，完整原版
入场回调、属性初始化、碰撞回调注册、同帧画面及第一章仍需继续接线与验收。
本轮平台执行和源文件哈希以同目录production-audit.json为准；不把CPU或离场合同
当作Android洞穴、Switch真机或全平台完成证明。

后续属性阶段已接通场景接管点，复用同一运动所有者；完整入场仍开放。
见[怪物场景属性初始化](MONSTER_ENTRY_PROPERTIES.md)。MonsterSceneLifecycle目前由
组件合同创建，正式ChapterHost尚未创建它；本页的M01离场结果是实际原CPK组件
测试，不是正式章节中已运行过怪物淡出的证明。
