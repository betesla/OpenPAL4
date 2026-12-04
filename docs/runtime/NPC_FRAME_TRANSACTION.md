# NPC与全局Frame的准备和提交

2026-11-10：此前先提交NPC、再恢复全局Frame，后者拒绝时CPU生产者已经重新启用。
新增 `SceneNpcGraphicsResume` 与章节协调入口，先准备并完整验证候选，再恢复全局
Frame，最后无进一步分配/游戏回调地提交CPU。此项关闭NPC域的提前提交缺口，
不代表canonical player、SceneObjects及整个ChapterHost已统一协调。

## 准备句柄

`SceneNpcs::PrepareWorldGraphicsWithShadows` 复用原来的批量候选构造、身份/状态/入口
校验，返回独占句柄。`graphics_suspended`保持true，原动画消费者保持分离，准备
状态的转换锁延续到句柄提交或取消；重入、Advance、再次暂停/准备均被拒绝。
旧立即恢复入口也走同一准备实现，没有第二套角色/阴影恢复逻辑。

句柄`Validate`可失败但不发布CPU；公开`Commit`先重新验证，再执行提交。章节
协调器是受限friend，使用准备阶段已完成的完整验证，在全局Frame成功返回后调用
私有`CommitValidated`。最终阶段仅做预检、std::function/shared_ptr移动、现有
无回调的生产者重绑、prepared world-entry责任转移和状态清理，不捕获/分配、
不seek/Select/Enter/同步Frame、不调用工厂。原ActorPlayback::RebindPoseConsumer
的条件与CanRebindPoseConsumer一致，实际函数移动不分配。

## 取消与CPU寿命

候选先销毁并归还canonical words11..13及生产者租约，再解除准备转换锁；CPU仍
保留原冻结检查点。导入的world entry由目的地world保留，候选取消不代替其owner。
源集合只保存准备数据的weak引用。SceneNpcs析构会在Object::base释放前主动取消
准备，清空候选并断开owner指针；外部仍持有句柄时Validate/Commit安全拒绝。
不把CPU引用延长到其arena寿命之外，也不保留悬空canonical span供以后写入。

## 章节协调入口

`ChapterSceneRenderer::ResumeNpcGraphicsWithShadows` 执行：默认完整工厂准备NPC →
完整全局Frame验证/恢复 → 私有无进一步失败的CPU提交。全局层本身保持所有验证/
分配先于原生发布的契约；其拒绝触发准备句柄析构，CPU不解冻，目的地Frame与
canonical prefix保持原状态，可重试。现有全部组件/全局完整性门槛不放宽。
接口及句柄均仅含portable类型，图形平台没有进入上层API。

## 验证范围

原M01/1默认章节工厂：5名NPC、3份shadow、其中一名隐藏；两轮真实Engine退休/
重建，EGL/Android还重建native context。沿用完整Frame、CPU、实际播放器、mask
及场景图逐字节验收。新增较晚失败的坏脏根列表验证：准备期间CPU仍冻结、动画
仍分离；原始计划取消与生产协调入口自动回滚均能重试。
另在准备句柄仍被外部持有时销毁实际CPU集合，验证候选释放、Frame集合恢复原状，
失效句柄的Validate/Commit均拒绝；组件批量夹具验证公开Commit及重复提交拒绝。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/npc-frame-transaction-20261110/`。
最终执行与源码/二进制身份以final-audit.json为准；所有图像比较继续附原尺寸
并排和绝对RGB差异，不遮罩、不对齐、不加容差、不替换基线。

其他host owner、原EXE整帧、跨驱动图像、Q06整帧/流程及第一章仍开放。UI不迁移，
不构建游戏安装包，不操作原版参考进程；Apple设备验证延期。

## 最终执行

SDL、EGL、Android模拟器均完成两轮新Engine恢复，每端24项拒绝检查及CPU源析构
取消通过。18对协调恢复图、36对上一版图像回归、12对组件批量控制/恢复/续行图
和4对普通NPC/默认阴影回归，共70对必需RGBA图逐字节一致；每对包含并排及绝对RGB
差异。额外跨后端12对仍仅4对相同，保留FAIL，不以同端通过替代整帧门槛。
组件批量夹具另验证公开Commit成功与重复提交拒绝。原CSB首场景保护、普通NPC
两次Engine恢复及原J01等待任务、默认阴影生命周期、CPU公共头回归通过。
ARM64生产/诊断三源、Switch生产两源语法检查通过，没有游戏包构建。

后续主角规范存储、PlayerActions生产者与完整阴影恢复采用独立的显式准备事务；
见[PLAYER_RESOURCE_RECOVERY.md](PLAYER_RESOURCE_RECOVERY.md)。此入口不解除本文
关于自动ChapterHost跨域协调的保护，也不替代原版整帧/跨驱动验收。

自动章节入口的当前状态已更新：规范主角场景已接入怪物候选、UV、目标与时钟协调。
见[CHAPTER_GRAPHICS_RECOVERY.md](CHAPTER_GRAPHICS_RECOVERY.md)。上文“自动章节尚未接入”
描述的是该次历史验证状态；原版整帧、跨驱动及第一章门槛仍未完成。


Q06 palette follow-up (2026-11-10): the original-shadow abort is resolved;
see [Q06_SKIN_WEIGHT_COUNT.md](Q06_SKIN_WEIGHT_COUNT.md). Historical and
cross-provider visual differences remain failed gates, separately from recovery.
