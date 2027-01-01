# 运行时局部灯：vk.render.points@1

签名资源 render/light/points，选择一个包作为策略所有者。若还提供脚本，声明同包 render.points@1 的 structured 方法并由 handler 引用。参见本目录的 manifest、灯配置及 TypeScript。无需太阳包，也可与 render/light/sun 叠加。重启以重新协商设备能力，不要求设备具备 ray query。

- format=1；mode 为 query 或 raster。bias 是光线起点偏移，默认 0.35 世界单位。dynamicTriangles=0 仅静态场景，最大 65536；共用当前帧的真实形变三角形 TLAS，与太阳光预算取较大值，不重复建场景。audit=true 才请求原子计数，实际取决于设备。
- lights 可选。每盏 source=world（必须给绝对 position）、leader（探索时当前操控角色）、battle（上次发布的战斗模型角色）、effect（野外或战斗活动特效）、battleEffect（仅战斗）、cast（战斗中 attached_cast 非零的特效）。后五者 position 为可选世界轴偏移，绑定对象消失即无灯。可用 name 精确匹配效果名或战斗角色号，不传则选当前首个；最多采集 32 个活动特效，施法优先，未开始/已回收/等待中的特效不采集。多实例按脚本数组选取。
- color=[r,g,b] 每通道 0..4；radius=1..100000，power=0..16；默认半径300、功率1。shadow=0..1；emitter 半径 0..radius/2，samples=1..4；点状光源合并为一条射线。总计 4 盏、每个候选着色片元最多 8 条局部灯遮挡光线，超限拒绝。靠近终点或背向的采样会跳过。用有限范围、可微边缘衰减与几何法线余弦照亮接受面；正对发光圆盘分层取样，光线只追踪到光源前。samples>1 时可出现有限档位半影，不是随机时域去噪。
- handler 可省略。现有 service.json 的输入为 {format:1,seconds,dt,combat,leader,actors:[{role,position}],effects:[{name,position,cast}],remaining,rayBudget,state}；无领队时为 null。返回 {lights:[{position,color,radius,power,...}],state?}，动态灯只用绝对世界坐标，累加在配置灯后；state 为最多 4096 字节 JSON，首次 null，场景/战斗交替或换代清空，不写玩家存档。一次调用非法，整批动态灯丢弃、当场停止脚本，保留有效声明灯。该接口不向脚本暴露句柄、指针或图形命令。
- 绑定为本帧提交前的已完成模拟快照；战斗模型可能滞后一个呈现帧。默认采集实际 EffectDialog 根世界变换；可选 anchor 读取有队列和可见标志的特效子对象世界变换，不是逐粒子位置，未关联 attached_cast 的特效可用 battleEffect/name。主角、敌人、特效可以是光源，角色还可以遮挡；dynamicTriangles>0 时额外接收面为预算内的皮肤与物件，按当前骨骼及世界变换上传，原材质与接收复用同一缓冲和深度。半透明边缘、环境贴图、天空与 UI 不参与。材质采色取原漫反射与顶点色，不是完整 PBR。
- Windows/Android 共用 Vulkan，光栅同样有位置、颜色、强度、法线、距离衰减和雾；dynamicTriangles>0 时，光栅使用本帧最多八个动态原子世界包络估计接触阴影与半影，不是光追，不模拟建筑、地形的遮蔽或精细轮廓。设备或当前 BSP 无可用 TLAS、query 着色器不支持时走光栅；连内置光栅编译都不可用时仅保留原画面。Android 需要 PAL4_ANDROID_MOD_RENDER。停止整包后无额外灯光绘制、GPU 缓冲、效果遍历或来宾回调。

关闭 audit 适合游玩。verify.py 对照 runtime.log 与同一进程的 Vulkan stderr/Android logcat，具体可选断言运行 --help。不可把 mode=query 的配置文本、CPU 灯数或轨迹日志当作真实 RT 证据。

子特效的发射器位置、局部偏移、任务时间包络、多实例及脚本快照详见 [effect_lights.md](../../render/effect_lights.md)。只需要旧版根位置时，不添加 anchor 或 includeAnchors 即可。
