# 当前相机视锥与怪物渲染服务

RenderDevice::classifySphere 使用当前活动帧的真实相机，返回平台无关的
outside/boundary/inside。librw 后端直接调用 Camera::frustumTestSphere，
没有新增球/平面查询算法。空闲帧、失效上下文、非有限输入和负半径拒绝查询，
失败时保持输出不变；这是主机接口策略，不是原版损坏输入等价声明。

## 真实游戏分派

MonsterSceneRenderServices 将现有 MonsterSceneActor/Actors/Runtime 的原版
BaseObjectActivity -> GameResourceManager -> Animation -> CollisionActor
分派接到当前设备与 MonsterSceneGraphics。它使用真实管理器的 world sphere
进行查询，并检查场景/句柄/clump 身份；DrawClump 提交实际姿态、实例矩阵和
距离材质。后续回调归属复核已将 Output/Path/Move 移回实际 MonsterSceneActor，
复用共享 BaseObjectCallbackData 并读写它自己的状态和路径存储；不再由图形服务
接管这些游戏回调。未知 token 仍拒绝，只有经原版单字节 RET 证实的 7E1840 无副作用。

适配器在一次渲染调用内借用场景与图形。camera 参数是调用方传入的
逻辑身份，不是截断的原生指针；同一次分派必须保持该身份。投影矩阵和 eye
也必须来自当前相机。GPU 实例持有设备租约，图形发布失败保留旧设备与距离
owner；Release/Abandon 清除设备视图，空/旧图形禁止借用设备。

## 数学分叉及 librw 扩展

首次 2700 项对照在旋转相机的一个平面接触点出现剔除差异。首次分叉是 librw
普通 normalize 与原 SDK 的近似归一化；不存在通过 epsilon 或移动测试点放宽。
新增可选 Camera::frustumNormalCallback，保留既有 buildPlanes 算法，空回调
保持上游行为。PAL4 设备在引擎租约内装入此前已获准并逐位验证的 rw_math::Normalize，
退出/构造失败时恢复原回调。librw 不依赖 PAL4 头或算法，适配代码留在后端。

原 RwCameraFrustumTestSphere（0x759F60，104 字节）与规范原版
I:/Games/original/PAL4.exe 的实时字节相同；该函数仍归 rwcore.lib 覆盖，
未重建其私有实现。规则与证据见 classify_library_ownership.py 输出和本轮
query-byte-proof.json。原版 SHA256：
9b7f7824b47cb6a06893a544323bb4f9692a79321a052aeabb341ce4035f88c3。

## 验证范围

tools/frustum_probe 使用独立匹配 SDK 相机生成参考，包括透视、90 度旋转、
平行投影和冻结的实际 Q01 相机。3600 项球体查询覆盖内外、近平面/远平面、
侧面接触、零半径和跨多个平面。标准 SDL runner 新增 frustum 项。
相机平面另存逐位快照：前三种相机余两处正负零差异；实际 Q01 相机还存在
部分非零平面浮点位差异。查询样本一致不能外推为所有视锥输入或平面逐位等价。

M01/M02 受控原包图形合同改用真实设备视锥及此适配器：8/12 个实例通过绘制、
视锥外剔除、原可见位、剔除时跳过渲染动画但保留碰撞更新、时钟不变、上传
失败回滚、句柄失效、GPU 上下文销毁/重建。受控原点、活动值、动作和拟合相机
不代表原版场景进入。图形合同没有使用此处的游戏回调处理未绑定的玩法。

证据目录：H:/PAL4/artifacts/librw-frustum-20261107/。
最终 22 项 SDL 图形回归、20 个怪物图形合同、Linux 菜单/新游戏烟测、
Android x86_64/ARM64 编译及 Switch 46 源纯语法检查通过。SDL/EGL 各
3600 项分类无差异；平面快照仍有 6 个字位差异，其中 2 个是正负零。
32 组遮罩和 12 组独立 D3D9 纹理阶段图像保持一致。Q01 生产输出逐字节未变，
对原版 RGB MAE 仍为 1.6097159722。20 组怪物旧 GLES/当前 librw 对照及
实际原版 Q01 对照均附并排图和绝对 RGB 相减图；怪物旧端不是原版 EXE。
最终测试已移除现代渲染测试中遗留的直接绘制旁路，并重新编译/复测通过。
权威步骤、源码/二进制身份和范围汇总于 integration-audit.json。

非空 ChapterHost 的实际 owner/碰撞事件/Combat 接线仍待完成；章节绘制入口
后续已接共享角色阶段，见 CHAPTER_CHARACTER_FRAME.md。原玩法门禁保留；
阴影 BOX 扩展仍等待此前提案确认。UI 不迁移，Apple 构建
验证按用户安排延期，本轮不构建 Switch 应用 ELF/NRO。

## 扩展相机对照与首处分叉（2026-11-07）

后续对照扩展为 36 组相机、32400 项球体输入：保留上述四组，并对原 Q01
朝向/位置分别组合透视和平行投影、四种视窗宽度和四种近远裁剪范围。
报告另外保留完整 LTM 和八个角点，比较工具拒绝不完整报告和任何矩阵/角点
字位差异；平面字位及正负零单独报告，不以 epsilon、归一化零或配准掩盖。

首处分叉按顺序定位为：透视视窗角点的独立/连续运算舍入、平行角点的变换
加法顺序、平行相机对侧平面的重复叉乘。先调整既有 librw 透视表达式顺序，
再通过可选 FrustumPointCallback 复用已获准的 rw_math::TransformPoint；
平行对侧平面沿用原版复用法线取反。后两步使扩展样本的分类差异从 21 降为
1，再归零。回调在引擎退出/构造失败时恢复原值，空回调保持上游点变换。
本轮没有建立新的私有相机模块，查询仍使用 librw 的 frustumTestSphere。

两段原相机构建函数 0x75A3A0/0x75AA40 的实时 IDA 字节已与规范 PAL4.exe
核对完全相同；记录的旧输入路径不能作为当前磁盘 EXE 的身份依据。字节证据、
修改前后报告和最终回归结果位于
H:/PAL4/artifacts/librw-frustum-corners-20261107/。
此前四相机的六字位差异是历史结果，不再代表扩展后的当前实现。

最终 SDL 与 EGL ES3 均通过全部 32400 项分类，以及 36×12 个 LTM、
36×24 个角点和 36×24 个平面字位对照，正负零也没有差异。比较器对分类、
矩阵、角点、平面单字位篡改均返回失败，缺失快照行作为格式错误拒绝。
本轮最终代码同时通过 22 项 SDL 图形回归、M01/M02 共 20 个受控图形案例、
Android x86_64/ARM64 构建及 Switch 46 源纯语法检查；Linux 菜单/新游戏烟测
通过。完整步骤、二进制/源码身份和图像差分汇总于本轮 integration-audit.json。

此范围仍不覆盖非零 viewOffset（上层接口不提供）、所有相机/球体输入、
实际主线怪物 owner 接线或原版完整画面验收。Apple 环境缺失由用户明确延期，
Android/Switch 的编译证据也不能代替各自设备运行验收。
