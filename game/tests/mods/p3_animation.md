# P3.3：UV 实例工厂和签名策略

世界层从 UVA 解码 UvAnimationDictionary，以 Bind 创建 UvAnimationPlayback。实例
持有共享字典，每个有效材质拥有真实 librw Material 及其插值器，不按动画名字
合并时钟。结构化服务 pal4.rules.animation@^1.0.0 只收发 number 字段，不获取
原生指针。提供方由 profile.providers 选择，服务缺席或输出未通过检查时保留
本机有效值。

| 方法 | 输入 | 输出 |
|---|---|---|
| uvBind | asset、instance、material、slot、clip、count | clip：0 到 count−1 的字典文件顺序索引，−1 取消该槽 |
| uvPlay | asset、instance、material、mask | speed：0 到 16；phase：初始相位 0 到 1；dynamic：0 或 1 |
| uvAdvance | asset、instance、material、mask、time、duration、elapsed、speed | elapsed：本次非负增量 |

asset 是字典原始字节的 32 位 FNV-1a 标签，仅用于筛选，不是完整性校验。
instance 为当前进程内的关联编号，不是跨进程持久键。material 和 slot 从 0
开始；mask 为有效槽位的位掩码。所有源名称先经库的大小写不敏感规则解析，
策略不能掩盖损坏引用。只有源中非空的槽才进入 uvBind。未绑定槽不分配对象。
uvPlay 对绑定后的有效材质调用一次；相位按各槽时长分别换算，首次 Apply
以前即可读取初始矩阵。默认 speed=1、phase=0、dynamic=0，不逐帧访问 VM。
仅在 dynamic=1 时，每次 Advance 才向服务提供首个有效槽的当前时间和时长；
返回值替代原始增量乘 speed 的结果。若会导致单个槽超过 65536 圈或时钟溢出，
整材质改用经过预检的原始增量。实际插值、循环及矩阵组合仍由 librw 执行。

绑定和静态策略固定在实例生命周期内。更换提供者后重新 Bind 才选择新槽。
Restore 按当前实例策略构造候选并要求源字节和实际槽一致，不再次询问策略，
失败不影响当前实例。析构释放材质及共享字典，不执行脚本。一次性 Evaluate、
WithCurrent 流读取与实时播放实例相互独立。

## 无窗口验收

使用支持该服务的已签名 pal4.base 和与正式应用一致的 MOD 依赖目录。Windows
选用与宿主一致的 MinGW/Ninja；Android 额外传 NDK toolchain 和目标 ABI。

~~~text
cmake -S game/core -B <build> -G Ninja -DCMAKE_BUILD_TYPE=Release -DPAL4_MOD_HOST=ON -DPAL4_LIBRW_PLATFORM=NULL -DPAL4_MOD_COMBAT=OFF -DPAL4_MOD_DEPS=<deps> -DBUILD_TESTING=OFF
cmake --build <build> --target pal4_mod_p3_animation pal4-uv-animation-tests -j4
python -B game/tests/mods/p3_animation.py <pal4_mod> <official> <new-fixture-dir>
<build>/pal4-uv-animation-tests
<build>/mods/pal4_mod_p3_animation <new-fixture-dir>
~~~

在 Android 上携带同目录的 libpal4_combat_host.so 和上述同一份签名 fixture。
探针使用实际的应用租约、签名检查、规则桥、UV 材质、播放时钟与矩阵；
无窗口后端只负责 librw 初始化，无需游戏原始资产。核对官方 → 第三方 → 官方
三个生命周期，包含独立槽、停用、错误绑定拒绝、动态增量、时钟预算、恢复、
失败候选回滚、弱引用失效和实际 Material::numAllocated 回到基线。
