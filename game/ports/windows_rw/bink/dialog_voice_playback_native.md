# 剧情对白配音

2026-11-04：补齐 Windows 原生执行入口的完整配音链路。

## 原作依据

所有地址先经 `classify_library_ownership.py` 检查，再核对 live IDA。
`5DFB10` 仅在 GlobalData+20 等于1且语音编号非空时，将
`gamedata\PALSound\<编号>.mp3` 交给 `658E90`，单次播放并保存 executor+24
句柄。`658E90` 是普通 sample 播放入口；不应拿背景音乐流替代。
`65A380` 用 Miles `AIL_decompress_ASI(...,".mp3",...)` 解压，
`65BF60` 将解压 WAV 交给 `AIL_set_sample_file`，设置循环次数1和普通 SFX 音量。
`4B8080` 在清空/隐藏对白前停止并移除当前语音。
`4B8450` 的补齐打字和翻页分支不关闭对白，因此不停止语音。

## 所有权与接线

`NativeMilesSound2dRuntime` 接受 WAV/MP3，使用公开 Miles DLL 解码/播放接口。
解码结果复制到 sample 所拥有的缓冲，立即用 Miles 对应 free API 释放临时结果；
播放结束或停止后销毁 sample，再释放缓冲。补丁目录优先，随后读取基础 PALSound。

`NativeDialogVoicePlayback` 是应用范围的语音句柄拥有者，借用持久 SFX runtime。
主剧情、切场景重建及事件/定时脚本均通过 `MakeNativeScriptTalk` 读取实际设置开关
并复用该拥有者。缺失语音返回0，继续显示正文。不会编造不存在的配音。
CEGUI 对白隐藏回调同步停止该句；关机及异常析构先清回调、销毁语音拥有者，再退音频。

按原作，主动确认对白会中断该句。文字显示完不会自动中断配音；保持对白即可自然播完。
测试快进仍执行真实输入，可能提前关闭配音，不用语音结束强行改变原作剧情时序。

## 数值验收

`pal4_native_dialog_voice_original_tests` 使用实际 Miles、实际 MP3，数字主音量固定0。
45259完整自然结束为2400ms；测试还覆盖45261主动停止、重复关闭、缺失返回0、
补丁99001、与其他音效共存和实时音量修改。现有WAV/128轮sample重用回归通过。
日志在 `H:/PAL4/objs/dialog-voice392-original-test-final.log` 和
`H:/PAL4/objs/dialog-voice392-wav-regression.log`。

快照的 `scripts.voice` 提供开关、句柄、播放状态、真实Miles时长/位置及解码缓冲来源。
`pal4_compare_mainline.py ... voice-check --label <唯一名称>` 只读两端当前语音，
比较完整解码 WAV 的长度及 SHA256，含 WAV 头。原作来源为 live IDA600110/658070
单例、executor+24、AudioManager+52/+56样本范围、sample+8解码对象。
观测不调用原进程函数，不写其内存，不发送按键或帧额度。
没有可读的当前语音样本时拒绝验收，不能把双端空值当作成功。

硬件音频使用真实时间，帧门控不暂停声卡；两端毫秒位置不作为逐位相等条件。
单句解码一致和自然播放测试不等于已验证全游戏每句配音，也不是声卡输出波形比对。

## 双端实测完成（pair394）

原54.dat/global130201冷读档0/63帧数值一致；实际触发M15/2 func2003。
1289帧44782：完整解码451628字节，SHA256
`8da4a4a31dab4fff455d9041a78bf87d8ab5878ea2dd61b3729149f3fe0b6d67`。
1539帧44783：755756字节，SHA256
`acb05754b064430e4d7ca2565f12f857eb971e72bbffffdb7929f1bb3a495be5`。
两句均为实际原作/重编译输出，完整字节长度与哈希一致。
44783先观测playing=true，再不发游戏帧/按键，读到playing=false、7872/7872ms，
证明真实游戏中的完整自然播放。44782正常确认后1299帧，两端语音样本均移除。
25项Python回归通过；应用最终构建日志`H:/PAL4/objs/dialog-voice393-build.log`。
汇总及EXE/map哈希位于`H:/PAL4/objs/runs/dialog-voice394/dialog-voice-acceptance.json`。

观察器的两项更正保留在验收记录：sample路径为+32三字StringBuffer，非+36引用计数字符串；
原65A150移除sample但不清零数值handle，故关闭验收按真实sample是否仍在集合判断。
原先`voice-first-closed.json`的失败属于观察器要求错误，已由`voice-first-retired.json`替代，
不应解释为原作仍在播放。

原始设置文件配音开关为0。新增`-EnableDialogueVoice`启动选项只修改新建私有副本，
保持其他设置及剧情数据。运行器记录修改偏移/前后值；文件版本和结构校验失败则拒绝修改。
普通启动仍尊重用户已有开关；无须改写共享游戏目录。

2026-11-06 试玩设置修复：无配音现场的 settings+20实际为0。用户试玩现持久保存到 OpenPAL4-settings/pal4.set，退出不再删除。迁移当前设置并开启配音，仍沿原作 GlobalData+20 和普通 SFX 音量播放真实片段；没有用音乐流代替语音。听感与当前对白的最终验证留给用户。
