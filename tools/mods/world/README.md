# 灯屿 · 独立最小世界

本例是另一套基础玩法，而非仙四剧情分支。安装目录只需两个本地签名包，
其中 [lantern.isle](lantern.isle/mod.json) 是基础包，
[lantern.log](lantern.log/mod.json) 是可完全移除的日志扩展。
不依赖 pal4.base、原版数据、原版存档目录、物理普攻提供者或战斗脚本。
灯屿不代表官方基础包各领域已完成迁移。

## 从作者工程运行

沿用 S1 的本机作者工具、TypeScript 依赖与 CMake 配置；编译目标 pal4_mod、
pal4_mod_world、pal4_combat_host。准备器只写全新目录，缺省生成两枚临时测试密钥，
也可显式传 --key 指向本地作者私钥。构建调用原 build.py，并交给真实 pal4_mod inspect
验签、plan 解析锁；没有远程操作。示例变量由调用者指定：

    python -B tools/mods/world/prepare.py --host $hostExe --root $fresh
    python -B tools/mods/world/verify.py --host $hostExe --world $worldExe --root $fresh
    & $worldExe $fresh

最后一条启动独立命令行进程。启动自动返回地图；stdin 每行一个 JSON 请求，stdout 一行一个回执。
例如 {"op":"move","direction":"east"}、{"op":"interact"}、{"op":"attack"}、
{"op":"save"}、{"op":"load"}、{"op":"status"}、{"op":"exit"}。
过关路线：向东两格、点灯、向西两格、向南两格、向东三格、进攻三次、向东三格、交互。
不点灯直接去守潮人处，第四次进攻后落败。

进程测试只复制 library、trust.json、profile.json 和 profile.lock 到临时根目录。
检查撞墙、地图交互、战斗中保存、另开进程恢复、移除整个日志包再续玩、
日志包回归、胜负和退出、损坏存档不覆盖、错误签名和缺基础包拒绝。
准备器和 CLI 不给已有玩家安装做更新。

## 公开网格契约 v1

[独立入口](../../../game/app/mods/world/world.h) 与物理桥各自管理自己的会话。
调用 pal4_world_v1，传空会话指针的地址、UTF-8 请求和至少 65536 字节的结果缓冲区；
第一次请求为 {"op":"open","root":"绝对路径"}。exit 释放并置空指针。
返回 0 是成功、1 是 JSON 错误信封、2 是输入指针或容量不符合要求（未执行）。
播放器层只消费 data.view：title、tiles、x/y、mode、hp、enemyHp、light、message。
横向从左至右、纵向从上至下，坐标从零起。地图的 #、.、*、M、G 分别是墙、路、
灯、敌人和渡口。示例上限 32×16。输入映射和绘制归播放器，游戏状态转换归包。

* 当前基础包必须是 world.grid@1 的唯一有效提供者，签名资源 world/grid 描述地图、
  标题与消息。入口不依靠具体包名。startWorld(1) 接受协议；command 接收
  1 东、2 西、3 北、4 南、5 交互、6 攻击。field(0..6) 返回 x、y、HP、
  敌人 HP、灯、模式（0 地图、1 战斗、2 胜、3 负）和消息索引。tile(行优先序号)
  返回 0 保留原块，或用 ASCII 值覆盖；badges 用于作者自定义的跨包查询。
* 可选 world.journal@1 在 record(event) 内通过已绑定 modService 读取基础包的
  badges，写自己的发现位。基础包无需知道扩展存在。capture(0) / restore(value)
  使用单个 i32 快照；这是小型世界的明确限制，不存 VM 内存。新动作在 fork_active
  的新实例上恢复、执行、检查视图，成功后才发布。
* 单写者私有槽 saves/world.dat 使用共享 P4LAY001 封装，基础快照是本世界自己的
  JSON，**不是仙四旧档头**，不可作为 .pal4save 的仙四编号槽导入。世界和基础作者
  均须吻合；仅恢复匹配包 ID、作者、依赖和结构版本的层。未安装层原样保留。
  已有文件先 load 再 save；未读、已被外部更改或校验不通过时拒绝覆盖。
  不从存档解析路径、代码、信任记录或安装清单。地图演示不提供并发联机存储或云同步。

## Android NDK 无界面回执

仅供显式选定的测试机；不读取应用沙箱，不启动已安装游戏。先通过本地构建获得对应 ABI 的
pal4_mod_mobile_probe 与 pal4_mod_world，按需传 --libcxx 指向同 ABI 的 libc++_shared.so。
使用一份经授权的 S4 测试槽副本、同源 mobile 签名配置和上述同一份灯屿签名包。
以下 $remote 必须是专用全新 /data/local/tmp/ 子目录，$stage 和 $pulled 都是新建本机路径。

    python -B tools/mods/world/device.py stage --slot $testSlot --mobile $mobile --world $fresh --probe $probe --cli $cli --output $stage
    adb -s $serial push $stage $remote
    adb -s $serial shell sh "$remote/run.sh"
    adb -s $serial pull "$remote/receipts" $pulled
    python -B tools/mods/world/device.py check --input $stage --receipts $pulled

脚本不自动运行 adb。run.sh 拒绝非临时目录和已有输出。S4 入口使用游戏的
NativeGameSaveArchiveReader、ReadGameDataSaveSection、MountLayers 与原生 GameData 写回，
只将计时值增加 1 并另存 23.dat，复读档头、剧情变量、外观和未知层；基础游戏后续区段
按字节保留，不假装已完整反序列化队伍、地图或背包。S8 在两个独立进程中完成获胜、存档、
读档和退出。check 对比来源及设备文件 SHA-256、锁、分支、CRC 和完整层区字节。
回执包含测试存档及构建身份，仅供私下验收。**通过只说明该设备上 NDK 无界面路径可用，
不代表 APK 启动、触屏/画面、真实剧情推进或任何其他设备通过。**
