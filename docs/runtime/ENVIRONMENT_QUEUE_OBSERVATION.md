# 原版真实队列与当前遍历分叉

2026-11-07。接续球体数值/静态分类对照。本轮取得了真实排序入口与回调记录，
并没有修复完整世界遍历，也没有将未通过项改成验收通过。

后续更新：世界扇区与Frame关联已生产接线，该原实际301项环境队列的输入和回调
顺序均严格通过，见[当前实现与验证边界](WORLD_SECTOR_RENDERING.md)。下文10处失败
是接线前的历史证据，仍保留，不再代表当前此队列的结果；完整世界阶段仍未验收。

## 真实参考的取得

`ports/tools/original_queue_probe` 是独立Win32诊断工具，不进入游戏发行包或移动端
链接图。它校验两个固定指令前缀后包裹660120与77F7E0，执行原函数并记录整数，
不改变候选、距离、材质或返回值。自测覆盖原结果、参数/栈、跳板与逐字节恢复。

原参考PID71872先以request10零额度确认held，然后明确给request11一个17ms额度，
completed/granted从1到2，clock5385770到5385787。没有重复输入或重启。画面观察
request3首次等待超时后只用resume读取同一请求，没有重发捕获。
新旧相机矩阵、距离引擎数值相同；完整画面有0.0018152778的RGB MAE，不能把
新图当作旧图全同。两帧配对与相减图保留在original/queue-capture-frame-change-*。

采集完成后原渲染线程在既有持帧Sleep(1)处由事件等待，回调返回地址被记录。
移植端GPU测试在此期间串行执行；测试结束须恢复原入口字节、Sleep导入并唤醒。
本轮已完成恢复：`original-queue-restoration.json`确认两处入口逐字节恢复、Sleep
目标回到观察模块之外；Release返回0，随后request12零额度回执确认仍为completed/
granted2、clock5385787，没有额外推进。观察中的CPU耗时不能用作性能门槛标定。

证据根：`H:/PAL4/artifacts/librw-original-targets-20261107/`。

## 这一帧实际包含什么

`original-queue-capture.json` 的入口使用真实begin/end，没有从容量或旧内存猜长度。
三组入口/结束与回调的控制字始终为127；排序结束均恢复end==begin：

| world队列偏移 | 实际条目/实际回调 | 不同距离键 |
| --- | ---: | ---: |
| +268 | 0 / 0 | 0 |
| +300 | 120 / 120 | 119 |
| +284 | 301 / 301 | 294 |

环境301项明确为clip284、clipNA17，没有重复Atomic。+300的117项属于已观察到的
主角Clump，另外两个Clump分别有2项和1项，其业务owner尚待识别，不能用空队列代替。
原记录、完整性核对及CPU输入分别为original-queue-capture.json、
original-queue-integrity.json、original-queue-replay.bin。

后续只读名称树／对象Clump链已识别另外三个Atomic：title01/OT03两项、
item008/DFB1一项；主角本身为131项中117项入队。原先“未识别”结论保留为历史，
当前所有者与134项加载期分类对照见[角色队列绑定](ACTOR_GEOMETRY_QUEUE_BINDINGS.md)。

`original-queue-cpu-replay.log` / `environment-queue-replay-run.log`：把三组真实输入
交给现有共享 `RwGeometryPlugin::SortAtomicGeometries`，全部实际回调顺序精确复现。
它验证了这些输入上的排序器，不代表移植侧已经产生相同输入顺序。

## 当前移植侧：集合正确，顺序未通过

新增平台中立 `SceneSubmission` 观察接口，能记录原Atomic ID、入队/实际绘制阶段、
距离键。它显式启用才捕获；关闭时不把std::function sink放入常规延迟命令。
延迟命令持有sink及实际原生资源，caller renderer退场后仍可正确flush。

`environment-queue-final-native/` 使用真实原CPK的clip和clipNA，合并到当前共享
SceneRenderQueue。对照结果在 `environment-queue-final-comparison.json`：

- 301个候选的多重集合完全相同；301个距离键的多重集合也完全相同。
- 原版入队交错访问clipNA/clip，当前按层遍历，输入次序不同。
- 存在同距键，当前最后有10个回调位置不同，明确 `original_equivalent=false`。
- 比较器的 `--require-order` 在此证据上必须失败；不能用已有23项回归通过覆盖它。

最终严格命令确实返回1，保存在 `environment-queue-strict-result.json`，不是被忽略
的测试失败。既有23项回归通过；它们验证资源/渲染回归，不替代这一项原版顺序门槛。

`compare_environment_queue.py` 仅用原指针把观察记录映射为资源ID来比较，不向产品
注入原顺序，也不按地址排序。没有为当前五组交换加特殊同距规则。

`environment-queue-final-native/verification.json`确认renderer先退场后仍实际提交
301个入队/绘制事件，sink及原生资源持有有效。最终Android无资产APK安装读回
一致，实际新游戏进入Q01/N01，同PID EGL1→2后暂停状态/像素相同且单步通过，见
`android-environment-queue-package.json`及`android-environment-queue-context/`。
17个Switch源纯语法检查通过；没有构建应用ELF/NRO。UI逻辑未变。

本轮汇总：`environment-queue-integration-audit.json`。实际加载的首版观察源码保留
在`original-queue-loaded-source/`，二进制哈希见arm plan；最终工具另加一次性Arm
保护与完整路径校验，已编译、自测并验证同名不同路径拒绝，不改变已采集的回调。

## 下一项实现需要什么

后续公开SDK/原进程全环境关联对照已取得：见
[世界扇区接线证据](WORLD_SECTOR_INTEGRATION.md)。3746个球、84组边界和全部环境
成员顺序一致；SDK访问顺序组合实际native筛选后，301项输入次序精确复现。
这仍是独立oracle证据，生产队列的10处差异尚未修复，不替代原严格失败结果。

live IDA及原文件字节确认：77DE40 RpWorldRender调用77F620的可见扇区枚举，
回调77DE60 WorldSectorRender。五个相关原函数字节均与指定PAL4.exe一致，见
original-world-traversal-ida.json及original-world-traversal-exe-audit.json。
当前librw world.cpp的World::render明确只有Clump循环，并注明需要world sectors；
不能把交换整层顺序称为原版扇区遍历。

2026-11-07补查官方上游：远端HEAD仍为当前固定提交
`18532c2e13efbc1aa43f0b00b4459831f9414de0`，没有可直接升级取得的新版。
GitHub完整递归文件清单未截断；world/sector/bsp/addon路径候选仅有
`src/world.cpp`。这份路径检查不能证明其他名称的文件完全没有相关算法，
但结合当前World实现，尚未发现可直接接入的完整世界扇区模块。
清单保存在证据根`librw-upstream-world-inventory.json`；没有替换第三方源码。

用户已确认暂无Mac构建机及iPhone/iPad，因此Apple构建与实机验证延期，
不重复询问设备；公共接口仍保持平台中立，现有主机/EGL/Android验证继续。
Switch暂维持语法检查，未因此新增应用ELF/NRO构建或部署。

后续应在librw图形所有者边界集成原世界分区、环境Atomic扇区关联、相机可见扇区
顺序与每帧去重，再接入当前共享分类/距离/排序；上层继续只传中立数据。优先复用
已有BspWorldSource和公开库能力，并用SDK公开接口生成独立扇区/关联oracle；不从
这一个原帧生成运行时顺序缓存，不复制私有SDK对象布局，不修改已验证排序器。
还要识别并接回真实+300的120项及+268/+300/+284完整尾部阶段。

验收须首先使同一原帧的输入序列和全部回调都相同，再扩展其他场景/相机、别名与
同距情况，并完成资源回滚、EGL重建及并排/相减图。四个历史材质状态、世界地面
阴影、动画、非空战斗、完整第一章和各平台实机验证仍不因此完成。UI不在迁移范围。
