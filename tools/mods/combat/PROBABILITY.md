# 战斗概率规则

签名后的 pal4.base 通过 pal4.rules.probability@1 提供六项结构化规则。输入、输出均按 manifest，输出为单个 value 数字。无该接口的老包、无包、调用失败或结果无效时沿用本次已读原生值，不重试、不补抽。抽样和严格比较在原流程，闪避额外修正在返回之后；宿主不传本次随机数、内存地址或虚构角色信息。

- probHit / probDodge：输入为原始属性字和表系数，保留 uint32 差转 int32、单项舍入 f32 再相加，最终在 [0,1]。
- probCritical：上限 1，负值不截断。分母为零或非有限值按原实现在宿主处理。
- probFloat：属性阈值不夹取，默认加的是 0.01f。probMultiplier：暴伤乘数非负，原式严格小于零才替换为 0.01f。
- probIndexed：三组编号 1/2/3，索引上限 5/6/1；越界不读表，直接使用有符号索引转 f32 作阈值。

第三方只需声明 requires.interfaces 与对应的结构化服务 Hook，指纹由目标与输入输出 schema 算得，无须更换引擎或基础包。见 test_probability.py 中临时签名示例。与旧版结构化服务一样，更换官方包后应重新生成目录、锁和签名，不能沿用旧包摘要。

验证：先运行现有 combat_probability_calculator_tests.cpp 对应测试目标（保留原先无服务路径并插入模拟拒绝/越界/非有限、真实读数次数及临界比较），再执行 python -B tools/mods/combat/test_probability.py <pal4_mod> <含library和trust.json的新官方目录>。后者在同一个无窗口宿主验证官方 → 第三方 probFloat 替换 → 恢复官方，其他方法仍逐项对照。实机另用固定槽、固定种子的同一场战斗，比较旧/新官方每次实际行动与结果，检查服务计数及回退。服务层对照不代替实机。
