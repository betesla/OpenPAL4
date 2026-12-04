# 移动端剧情配音

2026-11-05 wave15接线验证后再次复核：两个本地master仍为`1e4e68e2`，已是当前HEAD祖先，
未配置远程。本批对白／声音／设置双平台6项回归通过，记录于
`H:/PAL4/artifacts/android-mainline-wave15/final-results.json`。Android共享库及Linux SDL完整程序
链接通过；未重装held游戏或重做真实MP3播放验收，未构建Switch。

2026-11-05 wave12再次核对：当前HEAD为`0d3a30d8`，已包含master的配音提交
`1e4e68e2a6e27ae0f784e15dee56c603bba74fda`；两个本地工作树master一致，未配置远程。
本轮Linux与Android x86_64的对白／声音／设置六项合同全部通过，
命令、退出码及二进制SHA256见`H:/PAL4/artifacts/android-mainline-wave12/final-results.json`。
这次没有重启游戏或重新验证实际MP3解码，也没有生成APK／NRO；实际播放证据仍是下文历史专项。

2026-11-04：已合并master提交`1e4e68e2`，随后接入便携对白／音效链。
原版证据与Windows实测见[原生配音说明](../../game/ports/windows_rw/bink/dialog_voice_playback_native.md)。

2026-11-05 wave9复核：两个工作树的本地master仍为`1e4e68e2`，当前分支已包含该提交，
没有更晚的本地提交或已配置远程可拉取。Linux／Android x86_64对白、声音和设置回归共6项通过，
命令与二进制SHA256见`H:/PAL4/artifacts/android-mainline-wave9/parent-results.json`。
这是现有配音链的回归验证，未重跑下面的真实MP3专项APK，未生成NRO。

## 行为与所有权

复用`ScriptTalkHandler`的5DFB10逻辑：配音开关为1且语音ID非空才创建
`gamedata\PALSound\<ID>.mp3`的一次性普通sample，句柄仍走共享executor+0x24接口。
`DialogServices`借用`SoundServices`，持有当前语音句柄；平台继续使用现有音效队列，
不占背景音乐通道。补字／换页不停止语音，实际关闭对白、退出会话或异常清理才停止。
自然播放结束后再次关闭不重复提交停止命令；无文件返回0，正文照常显示。

Android使用现有`MemoryMediaSource`交给MediaPlayer异步解码；SDL／Switch继续使用
已初始化MP3支持的SDL_mixer普通chunk通道。文件读取后直接驻留内存，未创建音频缓存文件。
便携读取复用统一原声资源入口：先读`PAL4/gamepatch/gamedata/PALSound`，
再读`PAL4/gamedata/PALSound`；保留原文件名大小写兼容。存在但无法读取／损坏的覆盖文件明确报错，
不悄悄回退到基础文件。
SoundServices报告中的WAV元数据不表示MP3已经解码；MP3实际格式、输入SHA256、
时长和生命周期以Android平台媒体事件为准。

便携设置升级至版本5，长度仍64字节，原选项字bit0为教程、bit1为配音，CRC覆盖所有选项。
保留版本1～4的读取兼容。为落实本次加入配音的要求，首次与旧版迁移默认开启配音；
版本5保存的关闭选择会保留。此默认值是移植端偏好，不声称与PC已有设置中的关闭值相同；
严谨对照时须两端显式使用同一开关。`SettingsServices::SetDialogueVoiceEnabled`提供原子保存入口，
游戏原设置页面上的交互绑定仍待完成。

## 验证边界

宿主回归覆盖共享对白的开关／空ID／缺失、补字／分页继续播放、关闭／析构停止，
音效独立句柄、原字节传输、自然完成后不重复停止，以及设置版本迁移与CRC。
合成MP3头仅验证传输，不作为解码成功证据。原始脚本引用的681个非空ID中，
电脑原目录实际存在645个MP3，已传入模拟器并逐文件校验SHA256；缺失文件不造假补齐。

本轮证据目录`H:/PAL4/artifacts/android-whpx-20261104/`。
`voice-resource-transfer.json`记录资源校验；最终APK实测见下节。
Windows的Miles完整WAV哈希一致结果不能外推为Android／SDL解码输出逐字节相同。
本轮未生成NRO，Switch实际播放验收按用户要求留到第一章通过后执行。

## 配音专项APK实测（0.2.30历史基线）

Android x86_64 `0.2.30-mainline`已安装，设备APK读回SHA256与构建产物一致：
`2991573be057cc0daf318643c4744a7753d8b32681b10448e72fe29f369a7a2b`。
APK不含游戏资产，精确未剥离符号与安装库的ELF build ID一致，记录于`symbol-pair.json`。

启用宿主音频的WHPX／800×600模拟器上，从新游戏使用正常菜单点击、X跳过两段视频、
A推进对白完成以下验证，未设置剧情变量／位置或完成标志：

| 项目 | 结果 |
| --- | --- |
| 40001缺失文件 | 句柄0，正文照常显示并推进 |
| 40002真实MP3 | Android `c2.android.mp3.decoder`，2136ms自然完成，位置等于时长 |
| 40004真实MP3 | 总长3552ms；补字保留播放，关闭对白在452ms处停止 |
| 输入资源 | 两段MP3输入SHA256与电脑原文件一致 |
| 音效事件 | 本轮无sound_failed；背景音乐使用独立通道 |
| 当前节点 | 第5句40005对白，仍可继续推进 |

`final-voice-acceptance.json`、`final-media-events.jsonl`和`final-voice-inputs.json`保留最终APK证据，
`voice-host-tests.log`另覆盖补丁优先、大小写兼容、损坏覆盖文件拒绝回退和设置保存失败回滚。
本轮没有进行新的PC原版同输入画面对照，不计入青鸾峰整章验收。

后续`0.2.32-mainline`已经进行PC原版／安卓前25句对白及教程关闭对照，
具体结果和包哈希见[第一章主线推进](CHAPTER_MAINLINE.md)。上表的第5句是配音专项的历史
停止点，不是当前主线进度。最新源码另覆盖怪物脚本抢占对白：取消真实等待后只停止本句
语音一次，不发送完成令牌，保留头像资源并按原Hide的右侧布局供下一句使用；Linux和安卓
独立对白／脚本栈／怪物脚本合同通过。该源码修正尚未装入0.2.32游戏APK，不混同验收版本。

![安卓第5句对白](H:/PAL4/artifacts/android-whpx-20261104/final-android-dialog.png)
