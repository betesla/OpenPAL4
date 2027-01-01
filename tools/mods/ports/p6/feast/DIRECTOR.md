# P8.4：同一个宿主，两个签名演出包

新包不走旧的六席模板。旧 `interaction.roster`、P5 固定交互和普通时间轴仍由各自兼容路径处理。新包声明 `interaction.director`，通过本包提供的多实现 `scene.director@1.x` 结构化方法接收事件，返回状态与一批命令。游戏主线程校验并提交；渲染和混音回调不调用脚本。

## 复跑（本机私有素材）

在工作树根运行，先准备本文同目录 README 中的 P6 1.2.11 工程 `feast3/local.feast`、私有签名以及原版 1488 个块。转换只读旧工程，无网络操作。

```powershell
$env:PYTHONPATH='I:/PAL4/objs/mod-s3/sdk'
$env:NODE_PATH='I:/PAL4/objs/mod-s0-lab/tooling/node_modules'
$env:PYTHONUTF8='1'
$dir='tools/mods/ports/p6/feast'
$cli='I:/PAL4/objs/mod-s4/vm/pal4_mod.exe'
$r='I:/PAL4/objs/mod-s4/p8/feast'
python -B "$dir/director.py" --host $cli --root $r
python -B "$dir/director_test.py" --host $cli --root $r
$env:PAL4_DIRECTOR_REPLAY=$r
# 运行已构建的 pal4_mod_scene_timeline_tests，重放上述脚本产生的 receipts.json。
```

分别得到 festival 和 trio 独立目录。两个配置用相同 `pal4.base`、相同 VK 可执行文件、同一个原始块库；切换配置，不要把两个占用同一屏幕区域的 UI 合并。没有复制、修改或再分发音视频。命令行验收检查签名、plan、激活、真实 JS、按钮路由、切换和停用。C++ 事件重放额外检查场景构造、命令引用、模板和布局校验；两者均不能代替设备上的模型、音轨、手势、UI 和余额实测。

- festival：local.feast 1.4.0。Q04/CN11 或 CN11Y 的原 13 号私有档；开宴、邀客、近桌入座，点曲、选人、核价、付款。规则在 festival.ts，含六人同族去重抽选、留位、五曲一至五人、阶梯入场、收费与撤销、对饮、手腕道具、邀舞、暂停和结束。主档金钱仍由隔离账本投影。月桂附近或中桌席位附近才能开宴；先站在一垫邀客，再去同桌另一垫入座。等待进场站稳，点角色或姓名前进一步，换批保留已选。第一人称饮酒时可看杯随手抬头，斟酒看酒线，撒钱看粒子。不是原版 NPC 菜单注入；原交互仍可用。
- trio：local.trio 1.1.0。相同房间，点「三人秀」，首按钮轮换、第二个开场，结束按钮或自然结束。固定三人从四人队列轮换；不需要桌席、NPC、钱包、抽签或付款。点中间演员或「特写」向前移动并跟拍，再点「归位」撤回。逻辑动作 100–105 重排到四个触控槽，可使用任意预先声明的安全区域。未安装花间宴也可单独运行。

## P8.4 增量与设备复验

新版包要求 `vk.scene.director@1`、`vk.scene.patch@1`、`vk.fx.emit@1`。旧版 P7.3 的已签名包仍可直接复验，不要把新版输出指向旧工程。两份新包都需用管理器分别生成含 apply.json 和流式库引用的配置目录。

```powershell
$replay='tools/mods/ports/p7/replay.py'
python -B $replay --case festival8 --profile $festival --slot $cn11 --exe $exe --data $data --out $newFestivalOutput
python -B $replay --case trio8 --profile $trio --slot $cn11 --exe $exe --data $data --out $newTrioOutput
```

P8 场景按真实时间轴门限注入按钮，P7 的 festival 和 trio 保持原批处理方式。使用无既往消费的 13 号私有档（中桌一号垫旁，初始金 50000），无同席自动验收；双人入座、非按钮触摸、剧情抢占和切换画质需另测。观察 observed.json 和同目录 PNG；Rml 几何提交数不等于人工观感。脚本版对原演员仅持有本场景的显示借用，不替换原地图或主存档。双队错峰基于作者路径，不是楼梯碰撞避让；线与爆点是无深度测试的投影图层，不是流体/金币物理模拟。

- `scene.patch`：actors 数组按 role 替换已部署角色的 path、clips 或 hidden；可另给 camera。时间单位秒，首键 0，相对于本次事件，保持音轨与未修改通道时钟。只可引用已载入动作，不支持任意文件。reset:true 恢复原始轨道、清空临时效果与命中；不重启音轨。
- `interaction.nativeActors:true` 启用限额快照 actors、samples 及注册舞台演员。patch.hide 为本包新一组原演员 handle，空数组归还；patch.sample 为至多 16 个 {handle,bone} 请求，下次事件带回采样数据。切换场景、失效或离场归还。过期句柄会拒绝操作。
- `camera.look` 的 eye/target 及 `fx.emit` 的 from/to 接受世界点或 {role,bone?,offset?}；bone 取 HAnim 层级索引，offset 为世界坐标增量。先绝对采样，再定位挂点，最后投影。line 需两端，burst 需起点，可设 count、size、color（0xRRGGBBAA）、delay，ms 为 1–10000；上限 32 发射器、256 段。
- `hit.bind` 以 role、可选 bone/offset、radius 和 id 绑定 **槽号**；radius 以屏高 600 为基准。按下和抬起需命中同一个在场槽，面板按钮优先，走原签名动作回调；hit.clear 清空。付款面板打开前撤销角色命中，避免在演员上误付。

## 接口契约

- 场景声明 `map`、`controls.choice`、空初始 actors；interaction 列出 director 方法、models（局部名 → 可用动作数组，空数组表示刚性道具）、可选 preload、tracks（音频名、相机和时长）、wallet 布尔值。模型、动作和声音仅从同包签名资源打开。启用钱包时必须有同包 economy/venue 策略。
- 输入 `{event,state,button,timer,position,nearNpc,seed,balance,ms,paused}`。enter / move / choice / timer / end 由宿主产生；ms 是时间轴快照，存在音轨时来自已处理的 PCM 帧（audio.clock），不是扬声器延迟校准值。纯函数返回 `{state,commands}`，场景状态最大 16 KiB，不进入主存档。卸载、切图、取消、异常清空场景、镜头、按键映射和未提交的预留。脚本不得通过全局变量记录业务状态。
- scene.spawn 是完整快照，id 为显式角色标签；model 必须属于已声明的本包模型。轨道格式沿用原时间轴；track 指定已注册曲目，相机可镜像、平移和调整距离。scene.close 恢复探索。新场景替换上一个场景并丢弃其临时动作、定时器。已占用音频时先切回无音轨场景再切歌。
- actor.play、actor.move、actor.attach 和 camera.look 按标签引用当前实例；时间单位 ms，delay 为相对延迟；动作必须已绑定，道具绑定实际采样的 HAnim 骨骼。camera.reset 恢复原镜头，input.claim 控制转头，audio.pause 控制播放，timeline.at 在指定绝对毫秒值分发一次 timer。每批最多 64 条命令，同时 32 个演员、128 个动作和 64 个定时器。
- ui.present 的 buttons 指定 id、text、slot；slot 必须在本包已声明的 0–31 号安全按钮区，id 可与区域无关。省略的按钮既不绘制也不命中；布局交换后下一次输入转为新的逻辑 id。ui.notice 用章内交互提示，不模拟系统键。
- wallet.reserve 只持有额度，可选 ticket 为场景内稳定的幂等键（缺省每个显式操作单独消费）；同场景同代才能 wallet.commit / wallet.cancel。先检查报价和资产，再提交账本。未提交预留在取消或舞台失败时释放。脚本规则负责处理余额不足；宿主再次独立核验。没有场景跨进程持久化或任意本地文件访问。
