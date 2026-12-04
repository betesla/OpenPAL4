# 场景阴影组合检查点与退休

2026-11-10：`SceneObjectGraphicsRuntimeState` 保存实际主角色检查点及可选
`ActorShadowBindingRuntimeState`。新增显式 `CaptureGraphicsStateWithShadow`、
`CanRetireGraphicsWithShadow`、`RetireGraphicsWithShadow`，不放宽普通入口的阴影拒绝。
组合检查点只覆盖该资源组件；world membership与跨owner Frame顺序仍由场景层协调。

## 所有权边界

捕获要求实际空闲主角色、健康阴影、同一规范92字前缀和已验证的真实姿态源。
退休前检查真实动画借用数和world handle。调用者须先保存全部组件及全局场景状态，
然后暂停生产者并释放动画借用；准备中的恢复候选不能执行退休。

退休先移除实际世界入口，再沿现有binding Close清理相机及规范words11..13，
释放姿态生产者、secondary服务、mask/light/camera、主角色和world引用，清除创建
shadow的回调。保留CPU规范存储与缓存model供恢复；不重放游戏显隐/移动回调。
此为显式正常退休，不支持已丢失设备的Abandon，不改变原Abandon拒绝。

`RestoreCanonicalSceneObjectResource` 创建批量恢复的prepared candidate：验证完整
主角色状态、缓存model、实际已导入的world entry，再采用真实canonical prefix与
shadow。prefix由调用CPU owner拥有并须活得更久。候选取消归还新阴影身份，但不
移除导入的world entry；只有现有SceneObjects/SceneNpcs commit可移交该入口责任。
独立detached工厂仍保留对shared canonical storage的强所有权。

## 验证夹具

`scene_shadow_adoption_contract.h` 通过真实原CPK角色与阴影、Q01 BSP验证：

- 组合捕获同时匹配主角色及binding完整状态；普通无shadow路径不虚构资源。
- 实际动画借用未释放时拒绝退休，检查前后状态相同。
- attached owner退休移除实际world handle并归还words11..13；退休对象不可再捕获。
- 相同CPU规范分配用新身份、新主角色和真实mask恢复，无Initialize/Enable重放。
- 新owner正常入场/离场、移动、旋转、Update继续与未退休控制组精确相同。
- prepared candidate取消保留实际已导入入口及主角色数值，归还其阴影身份。
- 创建工厂的独立寿命标记在实际退休时释放，避免旧CPU对象保留GPU创建闭包。

测试输出 `scene-shadow-retirement.json`、`scene-retired-restored-*.rgba`。对比继续
原尺寸并排和绝对RGB差异，无容差或替换基线。最终执行和源码身份记录于
`H:/PAL4/artifacts/librw-original-targets-20261107/scene-shadow-retirement-20261110/`。

SDL/EGL/Android三个最终夹具均通过；三对实际退休/重建续行图与78对既有同端回归
全部逐RGBA字节相同。该mask夹具SDL/EGL相同、SDL/Android仍有差异；不覆盖全局
Frame夹具已记录的跨后端整图失败。每个比较附原尺寸并排与绝对RGB差异图。
NDK ARM64和Switch生产源语法通过，CPU公共头检查通过且未引入平台图形API。
实际ChapterHost原CSB回归通过，不完整章节退休继续无修改地拒绝。

## 后续

SceneNpcs已接入显式组合批量路径，见 [NPC_SHADOW_BATCH_CHECKPOINT.md](NPC_SHADOW_BATCH_CHECKPOINT.md)。
默认NPC工厂及章节显式全局Frame入口后续已接通，见
[CHAPTER_NPC_SHADOW_RECOVERY.md](CHAPTER_NPC_SHADOW_RECOVERY.md)。SceneObjects、canonical
player及ChapterHost跨域事务尚未接入，原host拒绝仍在。此项不是章节恢复完成，
不证明原版整帧或跨驱动图像一致。未迁移UI、未构建游戏安装包、未操作原参考进程。

NPC与Frame的准备/提交及CPU源析构取消已后续接通，见
[NPC_FRAME_TRANSACTION.md](NPC_FRAME_TRANSACTION.md)，其他host owner限制不变。
