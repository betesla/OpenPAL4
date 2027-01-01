# 原生选择与独立肖像

在 story/nodes 节点中，choice 原生弹出 2–4 个选项；cancel 为从 0 开始的退回选择，to 只能指向后面的标签。底层用原来的 162、206、307 服务与原脚本等待令牌，回到同一上下文后消费一次结果，归还原先的选择列表和最后一次答案，不复用旧窗口 ID。

```json
{"op":"choice","question":"继续吗？","cancel":1,"options":[{"text":"继续","to":"yes"},{"text":"离开","to":"no"}]}
```

示例对白：`{"op":"dialogue","portrait":"guest","left":true,"text":"你好。"}`。同一包须提供 `vfs/portraits/guest.png`，不写入或替换原图集。名称为小写 ASCII 字母、数字或下划线，最大 80 字符。PNG 上限 8 MiB，每边不超过 2048。挂载检查归属、PNG 文件头和尺寸，呈现前走真实 UI 解码器检查数据；失败走原节点回退。新图每次发布使用单独的纹理名，当前页复制图像字节，不依赖已退役的 VM。

以下命令在本目录运行。脚本从获授权的原作者本地仓库指定版本只读取得 DTRA/B PNG，独立打包，不包含游戏数据或战斗。使用既有 M10 酒关 99 私有存档，按原剧情走到 shiyi001；不要与原 trial 节点同时启用。

```powershell
python -B choice.py build --profile $new --host $cli --repo $repo --base $official --key $pem
python -B choice.py verify --profile $new --host $cli
python -B choice.py reject --profile $new --host $cli --key $pem --output $newNegative
python -B choice.py play --profile $new --exe $player --data $data --slot $wine99 --index 0 --output $newA
python -B choice.py play --profile $new --exe $player --data $data --slot $wine99 --index 1 --output $newB
```

检查原生窗口完成、分支、不同肖像与回到原脚本的日志顺序。窗口过期 ID、取消和上次结果恢复见 game/tests/mods/story_dialogue_tests.cpp。日志并非像素级截图验证。
