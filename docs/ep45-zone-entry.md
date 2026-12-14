# WORLD-009 — 原版入图及周围实体快照绑定

本次新增 zone_entry_binding，供实际 VerticalWorldSessionSqlOwner 的 Runtime::Ports.configure_admission / VerticalWorldSessionAdmissionPorts.entry_services 使用。不是独立登录探针，也未在 isolated-roster 模式开启入图。

- configure_initial_admission 校验同一真实会话、已加载快照和角色身份，并从服务端已认证的 ZoneEntryState 复制 permission；不重置真实队伍、公会和副本访问权限。拒绝非有限坐标，不修正原版位置。
- make_zone_entry_services 在 world strand 校验实际 location 3 的等待会话和目标 RuntimeZone，持有实际 primary/instance lease；用既有 enter_zone_actor 执行原版入图。
- 入图外观广播使用已有 send_zone_cell_view；CellSnapshot 按原版裁剪的两格半径及 Z-major 顺序发送玩家、尸体、怪物、NPC、掉落物和门信息。玩家实时位置来自 ZoneUsers，不用过期快照。
- 原版 051c 速度包四个未初始化字节必须由明确的兼容策略提供，不能从宿主内存泄露或臆造原版字段。祭坛、NProtect、诊断及权限外观仍须真实提供者。失败不得报告入图成功。

## 组装与剩余依赖

先通过真正的 zone selection provider 选择主地图/副本，保留实际 selection lease 直到 WorldAdmission 安装等待成员关系，再由本适配器在入图时获取短生命周期 lease。不得用 raw zone 指针跨越异步调度。上游 WorldAdmission 自身处理位置 2/3/4、注册和成员关系，调用者仍需实现真实地图选择、访问检查、guild lock/rank、SQL save、ActorScene gameplay、NProtect/obelisk 和错误后的完整 drain。上游入图回调要求不抛异常；本适配器发现身份或所有权错误会抛出而不伪造成功，真实故障恢复/清理尚未联调。

授权 reference-link 增加网格范围/顺序测试（只验证已有遍历，不是完整入图集成测试），静态库包含本次新增适配器。尚未实际编译或启动真实地图。原版玩法和数值保持不变。
