# 错误退出与自动测试恢复

游戏的错误出口由 `error_recovery.cpp` 统一处理。普通退出仍沿原来的清理路径；
不可继续的应用错误改为保存证据、设置下一次加载 Dev Launcher，再以返回码0交还
homebrew loader，不进入“按＋退出”等待界面。真实错误类型存于恢复记录，返回码0
仅用于避免 loader 把应用错误当作待确认的装载错误，不能作为测试成功标志。

覆盖入口包括启动目录/SDL/GL初始化失败、脚本进入 `ScriptState::failed`、捕获的
CEGUI/标准/未知异常、`std::terminate`、SIGABRT，以及 libnx 能交付给用户异常处理器的
CPU异常。`userAppInit` 在默认系统服务可用后、游戏静态构造前安装处理器；main
中的初始化调用幂等。CPU处理器使用独立64KiB异常栈，保存PC/LR/SP/FAR和错误描述。

恢复路径不再展开游戏对象、运行C++析构或atexit，也不调用 `fatalThrow`/`svcBreak`。
SD记录使用启动时预先打开的独立原生FS句柄，避免复用发生故障的线程可能持有的
stdio/iostream锁；记录失败返回值不阻止后续loader退出。最后的退出仍通过libnx的
正常服务关闭与loader trampoline，不能把不受应用控制的驱动/内核终止当作已覆盖。

## 运行条件与可观测性

自动进入启动器需要当前 homebrew 环境支持 `envSetNextLoad`，并已存在
`sdmc:/switch/pal4-dev/pal4_dev_launcher.nro`。正常通过 Dev Launcher 加载的PAL4 NRO
满足该结构；直接作为原生NSO运行、没有homebrew loader的NSP不具备这项能力。
游戏STATUS新增 `automatic_error_recovery`，便于验收时核对。

启动时立即调用 `envSetNextLoad` 预设启动器路径，只有该调用实际成功才报告
`automatic_error_recovery:true`；不再只凭文件存在和loader宣称支持来报告可恢复。
错误路径直接使用预设结果，因此收集证据时再次异常也不需要重新配置loader。
正常退出仍执行原清理流程，随后同样返回启动器。

错误记录位于 `sdmc:/switch/pal4-test/logs/last-recovery.bin`。它包含类型、版本、
由启动器传入的精确NRO SHA-256、错误消息、设备tick、loader交接结果和关键CPU寄存器。
记录持续保留，表示“上次错误”，不是当前游戏仍出错的证明。缺失或格式不符时返回
`available:false`，不会把残缺记录解释为成功恢复。

新版Dev Launcher支持UDP控制命令 `LAST_ERROR`，用JSON返回该记录。控制台在启动器
运行时执行下列命令会直接读取并存档该证据，不再依赖已退出游戏的DIAG/性能端口：

```powershell
py -3 tools/portable/pal4_dev_console/console.py errors --host 192.168.1.4
```

两端都需要更新才能具备完整的自动恢复和记录查询；旧游戏和旧启动器不会因电脑端
脚本修改而获得这些能力。启动器回到等待状态，不自动反复启动刚失败的版本。

## 已运行的验证与边界

宿主进程测试编译并调用实际 `error_recovery.cpp`，在子进程中覆盖应用错误、terminate、
SIGABRT、带寄存器的CPU处理器调用、不支持loader的分支和长UTF-8消息。检查进程及时以0退出、
不运行析构/atexit、精确交接到Dev Launcher路径、持久记录、NRO身份及JSON消息转义。
2026-11-12 复跑并扩展至十个子进程场景，全部通过：额外覆盖工作线程未捕获异常、
启动器文件缺失及loader拒绝交接。后两种情况保留非零handoff_result，不能宣称已回到
启动器；首次启动不存在游戏目录时也由恢复模块创建完整记录目录。
上述场景还验证了游戏初始化前已预设返回路径、loader拒绝时可恢复状态为false、
重复初始化不改写版本，以及故障发生后不再调用loader配置API。
这些测试的FS/loader API为边界替身，不模拟Horizon实际CPU异常投递或服务关闭。
新增的SD写入失败场景验证：即使记录写入失败，进程仍及时以0退出、返回路径已预设、
不运行析构/atexit；空记录返回 `available:false`，不能当作已取得故障证据。

```sh
g++ -std=c++20 -O2 -Wall -Wextra -Werror -pthread \
  -Ifresh/ports/switch/tests/recovery_host \
  game/ports/switch/error_recovery.cpp \
  game/ports/switch/tests/error_recovery_tests.cpp -o /tmp/pal4-error-recovery-tests
/tmp/pal4-error-recovery-tests
```

Switch工具链已编译并链接独立 `tests/recovery_probe` ELF；符号表确认用户异常处理器、
异常栈和userAppInit为实际定义。游戏main和启动器也通过Switch编译检查。
控制台15项测试与启动器原有上传事务测试通过。本轮未生成NRO或更新真机。

2026-11-12 本轮复核：十项恢复进程测试、控制台15项测试通过，独立Switch恢复探针ELF
重新链接通过。192.168.1.4设备STATUS实际返回 `role:launcher / version:1.0 / ready:true`，
尚不是源码中的1.1启动器。故不能把源码与宿主测试的通过视为设备已经具备完整恢复能力；
后续明确要求生成NRO时，需要同时更新游戏和启动器，再执行下列四种真机故障验收。

独立探针接受 `application`、`terminate`、`abort`、`cpu` 四种显式故障参数，默认无参数
正常退出；最后一种执行真正的CPU trap。后续真机验收必须对四种故障分别确认：
设备自动回到启动器、没有系统确认框、控制口恢复、`LAST_ERROR`与注入类型对应，
随后仍可再次启动/更新。完成这些实测前，不能宣称Switch所有崩溃均已恢复。

内核强制终止、系统/驱动fatal、恢复前损坏loader环境，以及进程完全卡死且不再执行
任何恢复代码，不在当前进程内处理器的保证范围；这些情况需要另外的系统级监督机制。
