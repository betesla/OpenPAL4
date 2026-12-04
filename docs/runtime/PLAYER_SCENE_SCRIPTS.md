# 玩家脚本显隐与场景资源

服务 100 `giPlayerInTeam` 和服务 101 `giPlayerOutTeam` 通过 `PlayerEquipment`
复用 PC 的 `ScriptPartyMembership` 队伍操作。加入时按库存实例核对装备，清理
缺失或已由其他队员使用的装备，并将新成员排在队尾。退出时压紧队伍顺序。
队伍成员状态与当前领队、场景显隐由各自的接口维护。提示参数为真且成员状态
确实改变时，使用原版提示文本及音效。

Switch 冷读 slot91 后进入 Q01/N02 剧情 160500 曾在 `func2009` 指令 35 调用
`100(0, false)` 时中断。`pal4_portable_player_contract` 覆盖该调用、非默认领队、
装备校验与退出后的队伍顺序。

`PlayerSceneScripts` 是当前 arena 的借用者，复用 PC 共享
`ScriptPlayerActions::SetVisible`、`GameArenaScriptSceneCallbacks`，将服务71接到
实际 PlayerRoster、PlayerActions、PlayerWalks 和 ChapterSceneRenderer。
不另建动画、角色、碰撞镜像，也不改变当前领队或控制器选择。

服务113 `giPlayerCurrentSetVisible` 复用原版 0x5D5460 对当前领队的
`ScriptCurrentPlayerVisibility`；领队身份来自同一个 PlayerRoster，显隐通过相同的
场景移除和重新加入回调。非活动或未绑定的场景仍明确报错。新增接线和回归用例
尚需对应平台运行验证。

原版依据为5D3A20、51C500、51C590和4441A0。显现按离场→active1→入场执行；
离场处理真实阴影、武器效果、运动属性和几何登记。入场重启动画、启用阴影、
登记现有角色绘制队列，并从实际资源+DC初始化同一个SurfaceMotion。
仅接纳当前原始玩家的mode1资源；mode0和显式附加碰撞仍明确拒绝。

普通退出、切场和装载回滚先关闭本借用者，再销毁动作／运动／arena。
图形冻结恢复期间保留借用者；几何登记状态随ChapterRuntimeState保存恢复。
终止已完成图形退休的场景时，不调用退休的GPU／动画资源：先核实实际资源
GraphicsRetired、无未支持武器／附加碰撞，再清理实际CPU运动
绑定、activity及场景归属。正常运行退出仍执行完整原版共享离场回调。
取消恢复事务会还原冻结的规范资源图像，含逻辑阴影启用字段；不以该字段
推断GPU资源仍存活，物理退休由实际资源owner证明。

## 执行证据

证据目录：`H:/PAL4/artifacts/switch-player-scene-20261110/`。
Linux和Android原包洞穴诊断均自然执行过服务71，原先
func2002/instruction42的失败已被实际执行证据替代；下一失败为
instruction76/service121，参数m01-01-01,false。重复隐藏／显示、错误索引、
实际碰撞／几何／阴影消费者、资源不重复及领队／位置不变回归通过。
这是受控Combat宿主的隔离洞穴诊断，不是正常新游戏或可玩战斗验收。

资源退休测试首次暴露冻结玩家仍被正常离场调用而崩溃，见checkpoint1.log。
checkpoint2进一步暴露把逻辑阴影字段当物理退休凭据的错误检查，已撤回。
checkpoint3在Linux／Android均退出0：两个实际图形重建周期的800×600原始RGBA
前后一致，另覆盖恢复失败／取消及源销毁后的终止。每组附原尺寸并排图与绝对RGB
差异图。最终两端12条对白、364条移动记录、编号定位及玩家场景状态逐字节一致。
8项Switch、5项Android ARM64语法检查通过。完整审计见final-audit.json；
不删除首次失败证据。
原版静态字节核验不能单独证明运行时等价。当前未构建APK／NRO。
