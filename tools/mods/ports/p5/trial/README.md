# P5 事件接管：从原 CSB 节点插入试炼

这是用《帐里人》原版台词和配音验证通用接口的私有试验，不是原作者签名的正式移植。源码从 pal4plus-mods 的 host-v2 提交 007a576ece6ab25c1ae1b7d4f0806c7cb6d97d22 读取。只读原始文件；录音、剧本、游戏私有档、生成的工程和密钥全部留在仓外。工具不需要、也不会加载 RW 的 DLL。

## 作者协议

用独立资源键 story/nodes/<名>。例：

~~~json
{
  "format":1, "module":"M01", "entry":"func2003",
  "anchor":{"op":"giFlashOutBlack","occurrence":0,"count":1,"expected":[1.5,true,true]},
  "when":[{"global":0,"cmp":"eq","value":10600}],
  "mode":"chain",
  "steps":[
    {"op":"wait","seconds":0.2},
    {"op":"dialogue","text":"试炼马上开始。"},
    {"op":"checkpoint","name":"threshold"},
    {"op":"room","key":"chamber"},
    {"op":"battle","key":"boss","world":"M01","party":[1001],"win":"won","loss":"failed","escape":"failed"},
    {"op":"label","name":"failed"},
    {"op":"leave"},
    {"op":"original"},
    {"op":"label","name":"won"},
    {"op":"leave"},
    {"op":"resume"}
  ]
}
~~~

1. 入口是实际 VM 的语句边界，包括另一个函数内嵌套调用时的边界。anchor 用服务名称、函数内零起调用序号、总次数及完整常量旧值定位；不收字节偏移。支持 [P4 参数类型](../../../story/patches/README.md)，另允许结果被丢弃的 int/bool 调用。参数计算、歧义或旧值不匹配时拒绝。结构化 CSB 入口被接管时改由原 VM 承载原有调用帧，手写 AS 根不能静默覆盖。热更涉及剧情资源时重开章节。
2. 默认 exclusive。若两个包都声明 chain，且同锚又同基线，按有效锁 order 的依赖顺序运行；同一所有者按资源键排列。两份声明必须用不同资源键，否则资源胜者先行。排他与串联混用、重复排他、不同旧值或重叠接管区间均拒绝。串联不能改续跑目标，遇到 original 或宿主失败停止后续接管并还给原脚本。
3. 可选 when 数组取逻辑与。在每个比较中选择 global（0=主线，1–10=maze_var1–10）或 local（当前函数的正局部槽，只读现有数值字），cmp 为 eq/ne/lt/ge，value 为 i32。没有写主档、写局部变量或暴露地址的操作。branch 含 if、yes、no，jump 含 to；跳转只能指向本程序更靠后的 label 或 checkpoint。每文档至多 256 步，共至多 64 个程序。
4. wait 与 dialogue 经真实脚本服务调度，等待绑定原上下文令牌。配音填不含扩展名的标识，文件用 vfs/palsound/<小写标识>.mp3。room、battle 引用同一已签名作者包在 story/content/<名> 中的 rooms、enemies；离开与异常均回收临时资源。party 为 1–4 个不重复的原版角色编号。胜、败、逃跑按实际提交到场景的结果切换；真实 GameOver 若直接结束章节，不会伪造一次战后回调。
5. resume 默认在原语句之前继续。排他模式可用同格式 resumeAt 指定同函数稍后的另一语句，不能跨入不安全的跳转、子调用或直接永久写入。original 及运行失败仍走原语句。checkpoint 只能在私有房间和战斗外保存；它将标签、签名内容摘要和进度条件写入本包的扩展层，不存 VM 栈、任意指令位置或原版数据。相同所有者、同内容、同进度且再次进入同锚才认领，在标签之后继续；正常完成后退役。它不是强制自动存档。常规存档仍受原版安全点约束；不支持同一作者包用同一存档层同时承载另一种私有 schema。

## 私有复验

~~~powershell
$p='tools/mods/ports/p5/trial'
$env:NODE_PATH='<Node 工具目录>/node_modules'
python -B "$p/fixture.py" --repo $rw --host $cli --base $base --key $key --output $packs
& $cli plan "$packs/conflict/library" "$packs/conflict/trust.json" "$packs/conflict/profile.json"   # 应拒绝
$env:PAL4_MOD_ROOT="$packs/wine"
& $exe --replay-story-rules $data
python -B "$p/verify.py" --mode chain --packages $packs --exe $exe --data $data --slot $m01 --output "$out/chain"
python -B "$p/verify.py" --mode missing --packages $packs --exe $exe --data $data --slot $m01 --output "$out/missing"
python -B "$p/verify.py" --mode loss --packages $packs --exe $exe --data $data --slot $m01 --output "$out/loss"
python -B "$p/verify.py" --mode repeat --packages $packs --exe $exe --data $data --slot $m01 --output "$out/repeat"
python -B "$p/verify.py" --mode post --checkpoint --packages $packs --exe $exe --data $data --slot $m01 --output "$out/post"
python -B "$p/verify.py" --mode post --resume --packages $packs --exe $exe --data $data --slot "$out/post/anchor/save/21.dat" --output "$out/postRead"
python -B "$p/verify.py" --mode post --resume --unplug $baseProfile --packages $packs --exe $exe --data $data --slot "$out/post/anchor/save/21.dat" --output "$out/disabled"
python -B "$p/verify.py" --mode wine --partial --packages $packs --exe $exe --data $data --slot $wine95 --output "$out/partial"
python -B "$p/verify.py" --mode wine --expire --packages $packs --exe $exe --data $data --slot $wine95 --output "$out/expiry"
python -B "$p/verify.py" --mode wine --early --profile $combined --packages $packs --exe $exe --data $data --slot $wine99 --output "$out/early"
python -B "$p/verify.py" --mode wine --checkpoint --packages $packs --exe $exe --data $data --slot $wine99 --output "$out/begin"
python -B "$p/verify.py" --mode wine --resume --packages $packs --exe $exe --data $data --slot "$out/begin/anchor/save/21.dat" --output "$out/end"
~~~

**分清验证层级：**

- `repeat` 在同一节点连续使用相同临时记录打两场，检查两次挂载、胜利与释放，且只回到原剧情一次。`pal4_portable_script_stack_tests <M10.csb>` 可单独验临时实例首次导入、换代重应用和单独卸载。

- `--expire` 只对已核验哈希的 95 坛输入副本把倒计时从 2156 秒调到 6 秒，等待原版 portrait 回调，自然执行 func2004，不按空格。超时先由原脚本发起 2585 + 两个 2530 的战斗，再以 `b:0` 清理剩余酒，不是 `func7002` 主动交酒的 `b:1`。测试使用现有隐藏回放的 `--test-combat-low-monster-hp --test-combat-restore-health` 通过前置战斗；只验分支、临时脚本来源、战斗接续和清理，不用来推断实际难度。计时器、地图到达等临时 CSB 副本以来源模块匹配补丁和节点；运行实例名、局部状态和销毁仍然独立。

- `$baseProfile` 为已激活、仅有基础包的配置目录；`$combined` 为 device.py 生成并 apply 的混装目录。`--early` 在首次空闲帧前尝试交互，`--partial` 用 95 坛的已核对输入，不应触发节点。`loss` 不使用要求胜利的战斗输入器，依靠先手高攻敌人打败试验队员；`post` 把检查点放在撤场之后，读档不应重战。

- short、full、chain、missing 从 M01/1 的 10600 档进入原洞窟事件。short 仅三句，full 使用两条分支合计 62 句中的 61 句。chain 的后置包资源键在字典序更靠前，实际必须按依赖后运行。missing 在已打开的私有房间中请求不存在的敌人模板；必须清场且继续原剧情。conflict 是两个互不允许串联的包，须拒绝。
- wine 在真实 M10/1 的 wineIsAll 场地事件中交酒，原脚本从 func7002 调用 func2003 再进入 shiyi001。拦截第 2 次 giCameraRunSingle，即 007；胜后交回原版 giFlashOutBlack 至 61003 提交段。仅使用原任务交酒累加，不重写原始脚本或重复发奖励。这里是原酒关交还，不等于已做完原作的直接转到财关、全部镜头与角色服装。房间用 Q03/XN09 实例与原版 101/106 作为替代；战斗是临时 2586 记录、基于 2501 的低血量测试模板，不是已核对过两套技能的完整飞天神女。
- 检查点回归必须显式 --checkpoint。测试宿主使用测试输入的冷档副本和标准 PublishChapterAnchor 在新私有目录写入 21.dat，校验原档主体字节不变，另验分支标识、层校验和和标签。--resume 在独立进程重新进入同一原触发点，原版仍正常交酒一次，仅 MOD 跳过已完成的前段；不在主档永久扣两次，不从挂起战斗直接恢复。
