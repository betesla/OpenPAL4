# S5.5 · 同场虚影与中文聊天

这是独立的会话进程与发布者样例。**默认离线**：未传开关不创建监听、不建立连接；
传了开关仍需房主主动创建或来宾主动加入。没有账号、战斗、存档、相机或键盘驱动接口。
仅支持可信本机调用方通过私有管道收发 UTF-8 JSONL，不读取工程目录、存档或命令脚本。

## 运行与核对

使用 Python 3.10+、支持 TLS 1.3 的 OpenSSL 和 cryptography（制作短期房间证书）。
在仓库根运行：

    python -B -m unittest discover -s tools/mods/network -p test_session.py -v
    python -B tools/mods/network/example/preview.py

本机 Windows Python 3.14、OpenSSL 3.0.18、cryptography 51.0.1 实测四项通过。
8 个本机进程（房主加 7 名测试来宾）停止发送模拟帧 5.2 秒后均在线。示例调用两个进程，
输出 peers=2、visible=1、messages=1、storyVisible=0，不输出邀请码或聊天内容。
**仅测 IPv4 回环**；不是八台设备、跨网、独立出口、VK 画面或键盘集成验收。

## VK 接线约定

1. 仅在有效锁授予 network.session、玩家明确开启、当前代次已经激活时，由可信宿主
   以固定参数数组启动 python -B -m tools.mods.network --enable-network；不要通过 shell 拼接。
   没有开关时只允许 status。普通脚本不能指定可执行路径、地址或获取邀请与恢复凭据。
   如需局域网，两端均需另外明确传 --allow-lan，房主 bind 指向本机某个具体 RFC1918
   IPv4。默认 127.0.0.1，不接受域名、公网、通配地址；没有公网发现或 NAT 穿透。
2. 专用工作线程串行写入一行、读一行，不能阻塞游戏更新线程。每帧最多 8192 字节（含 LF）；
   返回 {"ok":true,"data":{...}} 或 {"ok":false,"error":"固定原因码"}。
   未知字段直接拒绝。超过帧长时关闭管道，宿主应清空视图。推荐合并移动事件，
   每秒至多 15 次 state 和 15 次 poll。每位参与者允许突发 60 条、每秒补充 40 条。
3. 当前场景就绪才发 world；转场前立即清空本地虚影并发 transfer，剧情时发 story，
   禁用或无可见视图时发 hidden。消费最新同图 ghosts，在独立视图层画不可交互的虚影，
   用 members.id 查显示名，不更新角色、相机、碰撞、剧情标记或主档。超时、断开、切图、
   退出、错误时丢弃排队旧帧，重连成功后再发当前视图，不重播上次位置。
4. 聊天框获得焦点的当帧，在本地输入路由优先消费文本、提交键与取消键，
   不等异步响应也不向游戏传递本次按键。focus 只更改本地 captureInput；
   桥接层拒收未聚焦时提交的聊天；宿主在关闭聊天框、失焦、断开时释放输入。
   poll 的 chat 单独交给纯文本聊天层，禁止解析为指令、富文本或路径。
5. 仅 status 和固定原因码可供脱敏诊断；禁止记录原始请求、邀请、聊天、成员名称和地址。
   host 回执中的 invite 只进入玩家主动分享界面，不写入命令行、日志、存档或回放。
   房间邀请是**持有即授权**的不透明编码，包含连接地址、TLS 证书和随机口令，不是加密存储。
   TLS 使用独立短期证书与 IP SAN 校验并比对邀请内证书字节。邀请本身须经可信私密渠道分享；
   房主可读取聊天，协议不是参与者之间绕过房主的端到端加密。

## 一行一个请求

| op | 额外字段 | 效果 |
| --- | --- | --- |
| status | 无 | role、connected、version、capacity、匿名 id、captureInput |
| host | name，capacity，局域网可选 bind | 含房主总数必须明确选 2–8，返回状态及一次性展示的 invite |
| join | name，version:1，invite | 协商版本，不匹配拒绝；名字为 1–16 个字母、汉字、数字、下划线或短横线，同屋不可重名 |
| state | view | 如 {"phase":"world","map":"Q01","x":1,"y":2,"z":3,"yaw":0}；其他 phase 只能单独传该字段 |
| poll | 无 | members、ghosts、chat、captureInput；隐藏成员无位置，聊天队列每次取出后清空 |
| focus | active:布尔 | 独占聊天输入开关 |
| chat | text | 单条不超过 192 UTF-8 字节，拒绝控制字符；突发 3 条，每 2 秒补充一条，每人收件队列最多 12 条 |
| disconnect / reconnect | 无 | 来宾断开或恢复，同一进程内保留身份，服务器确认掉线后保留席位 30 秒；不恢复旧坐标 |
| cancel | 无 | 主动离开释放席位，房主结束则关闭所有连接，回到离线；EOF 同样结束 |

服务器短期离线席位显示 online=false。连接心跳每秒一次、网络读超时 5 秒，使用独立墙钟；
非正常断网后服务端尚未判离时，恢复可能暂报 identity，确认超时后重试，超过保留期则重新加入。
错误 protocol、invitation、duplicate、full、focus、rate、transport、disconnected 等不附带私人数据。

[发布者 TS 样例](example/mod.json) 只声明能力和虚影透明度策略，用常规 build.py
构建；[preview.py](example/preview.py) 展示宿主侧的固定进程入口与私有消息交换。
本目录不改变游戏默认启动路径；示例不会自动把 Python 服务作为原生插件装进脚本包。

## VK 私有目录桥接（待宿主绘制接线）

`GhostSession` 不启动进程、不自行判断签名：宿主必须从当前已验证的活动锁确认
`network.session`，并同时确认玩家主动启用；任一条件为 false 时不读写会话目录。
目录必须由玩家创建并只授权本机玩家；生成本次随机 nonce，不得复用旧 nonce。
玩家明确配置该目录的 `relay-config.json`，内容为 `{"nonce":"...", "start": ...}`，
`start` 是上述 host 或 join 请求。之后由可信宿主以固定参数数组启动：

    python -B -m tools.mods.network.relay --session-dir <私有目录>

仅经玩家额外同意时可增加 `--allow-lan`。不通过 shell 拼接，不将邀请放入命令行。
房主 invite 写入私有 `relay-status.json` 供玩家主动分享；关闭房间可删除配置文件，
该目录含敏感会话信息，调用方需按私有数据管理。启动顺序允许先创建配置和桥，
随后游戏每 150ms 最多发送一次状态；无新状态 2 秒时服务发布 hidden。

宿主在帧回调提供真实场景、坐标与阶段，并将 `GhostPresent` 的纯文本名称、聊天和
同图坐标交给非交互叠层绘制；切图、暂停、断连及逾 2 秒无新帧时清空。`GhostSession`
不修改存档、战斗、角色或场景。`GhostSession::Tick(ChapterHost&, DrawOverlayView&, bool)` 已读取实际主角及相机并向
持久 overlay 提交投影标记和聊天；宿主仍须创建 overlay、接入调用、提供签名授权及
准确的场景阶段，尚未完成编译、可见画面或真实网络验收。聊天发送和焦点输入也
尚未通过此目录桥接。
