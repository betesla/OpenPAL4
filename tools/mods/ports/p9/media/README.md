# P9.7：界面和媒体扩展

资源均为签名包内的 UTF-8 JSON。主机按锁中实际选中的资源逐项校验，语音/影片及布局开关必须归属同一签名包 ID，不能以同名资源跨包替换引用。各条声明有各自的资源键，关闭该包后原生界面仍由原来的游戏逻辑驱动。见 [生成器](fixture.py) 的完整清单。

## RmlUi

- `vk.ui.layers@1` → `ui/layers/<id>`：`{"format":1,"z":20,"controls":[{"id":"toggle","rect":[240,10,160,36],"text":"显示/隐藏","toggle":"hud"}]}`。800×600 居中等比坐标；每层是主机创建的一份独立非模态 RML document，文字转义，不能引入脚本、路径或外部 CSS。最多 16 层、每层 32 项。z=0…255，后绘制的项优先命中。支持 `fontSize`、`color`、`background`（#RRGGBB 或 #RRGGBBAA）；PC 左键和触屏按下/松开都在同一控件才触发。纯文字不吞输入。`toggle` 和 `action` 二选一，后者使用已注册的本包 `ui.actions` 方法和可选 i32 `value`。沿用探索模式的 MOD UI 开关，剧情、菜单、战斗不主动抢输入。
- `vk.ui.layout@1` → `ui/layout/hud`：例如 `{"format":1,"document":"ScenarioDialog.rml","enabled":false,"edits":[{"control":"EditDialog","background":"#143742cc"}]}`。上例按钮点一次后生效。布局以文档文件名（不区分 ASCII 大小写）及原生 data-name（精确匹配）为准；`@canvas` 指页面设计根。可设置 `rect`（父容器内 dp）、`fontSize`、`color`、`background`、`hidden:true`。同一目标重复修改会拒绝。未指定 enabled 默认生效；关闭或热换恢复最近的原生属性。只修改 RML 属性，不修改脚本、原生排版测量、键盘指令、位图或独立绘制通道；隐藏菜单不表示游戏状态也退出。

## 声音和影片

- `vk.voice.route@1` → `media/voices/<id>`：`{"format":1,"priority":0,"dedupMs":800,"finish":true,"lines":[{"text":"问候","speaker":"104G","voice":"hello"}]}`；声音放在 `vfs/palsound/hello.mp3` 或 `stream/palsound/hello.mp3`，只能选一种。匹配可见台词（收拢 ASCII 空白）和可选头像资源名；先精确找头像，后找未限定头像的行；同条件高 priority 胜出，平级冲突拒绝。每表最多 8192 行，合计 32768 行。仅对白开关打开且原语音号为空时为 giTalk 或随机台词补播。相同 ID 在 0…10000 ms 的窗口内重入不重播；finish 默认保留点击后尾音，设 false 则随对白关闭。新对白、取消、场景销毁、代次变化会回收旧绑定；不延迟脚本等待，不人为延长静音。已有语音号不改；经 PALSound 读取器的同名 MP3、WAV 可覆盖，未命中仍读原始资源。不是任意 SDL 播放通道的全局拦截；文件数仍受签名包限制。
- `vk.movie.source@1` → `media/movie/pal4a.bik`：`{"format":1,"sources":[{"codec":"mp4","member":"movies/chart.mp4"},{"codec":"bink","member":"movies/alt.bik"}]}`。每项对应同包 `vfs/` 或 `stream/` 下同名文件，最多四项。原片仍须存在。Windows libmpv 直接从已验证的虚拟流播放，限定容器并禁用外链；Android/iOS 仅 Bink 解码器，跳过 MP4。格式不支持、缺源、头无效、打开失败或首帧前异步解码错误会尝试下一项，最后回到原始影片；出帧后错误照常回报，不从头重播。复用标题相册与剧情脚本原有顺序、跳过及终止等待。

## 私有复验

`pal4_mod_presentation_pack_tests` 检查验签身份、归属、重复、越界、2652 行文本映射、去重和媒体头。以下命令需新 CLI、私有签名密钥、原始基础包和新版 VK，输出目录必须不存在。只生成 FFmpeg 的无声 MP3 和动态测试卡，不取用外部音乐或真实配音。

```powershell
$tool='tools/mods/ports/p9/media'
python -B "$tool/fixture.py" --host $cli --base $base --key $key --out $profile
python -B "$tool/live.py" --exe $vk --data $gamedata --profile $profile --slot $m01 --out $outStory
python -B "$tool/live.py" --exe $vk --data $gamedata --profile $profile --settings $privateSet --out $outMovie
```

第一步签包、应用、重放、调用 pulse(41)→42 后停用。第二步沿用 M01/1、10600 的 func2003 锚点，走两次相同的空号对白和真实 SDL dummy mixer；核对 RML 绑定、一个有效句柄和一次去重，并非声压或屏幕像素证明。最后一步在 v5 pal4.set 私有副本中只解锁首部影片，复用 Movie 标题测试的点击和回车两轮，检查真实解码帧、返回画廊和替换来源。两个探针均重新枚举 4K 测试屏，清除继承的显示器变量，不写源档。Android 需独立测试：同包仅 MP4 时应记录 unsupported 并回到 Pal4A.bik；不能把 PC 成功当成手机 MP4 支持。探索时可手动点顶栏 P9 MEDIA 验证按下/松开和动作请求，切换或卸载后复查。
