# 原版玩家死亡与复活绑定

固定 Eternity 9388749c5ceade45b2bf53ed12ec21dd8ad56579 的 ordinary Death 004586a0、EnterDead 004584d0、Rebirth 00459ec0。RetainedDeathLifecycle 同时实现两类原版 world port 的公共状态与尸体操作，绑定实际 ActorDeathMetadata（penalty/soul/deadline/code）、原版共享 life mode、raw resources、presentation motion（不是攻击 motion）、实际 damage reset 和 recover-change。NativeMobHitInputs.death 强制匹配受击 session。真实 Actor metadata 必须预先绑定，禁止猜测 inherited fields；noexcept 访问器的归属违例终止，不能返回影子字段。

死亡尸体使用同一个 ZoneObjectPools 和 WorldCorpses、当前 ZoneUsers 位置以及实际 zone entry direction，调用上游 ZoneCorpses::create，不增加广播。重复/外来对象与不合法几何为 host 防护；未链接对象回池；分配失败沿用无尸体路径。调用者必须提供同一实际池、zone 生命周期和真实 transport。复活使用全局尸体索引查询/移除、原版 mob_targeting_rebirth 和 admission pass；真实 movement、跨图、subject/instance/map 查询、party、取消操作、日志/经验和复活选择仍由具体派生 world 提供。此类仍为抽象适配器，未安装客户端复活 opcode 或自动超时路径，不猜测复活地点。原版无尸体或 MoveUser false 时仍可结束 dead mode，保留其行为。

原版 ordinary Death 仍显式拒绝未还原 PvP credit；固定 Actor 伤害账本只能读/reset，三分量伤害写入桥尚缺，不能通过 const_cast 或标量伤害替代。尚未组装真实 world provider，未执行授权构建、SQL 或原版客户端联调。新增 damage、mob_targeting_lifecycle、mob_targeting_lifecycle_ordinary、mob_drops_actor_rebirth 四个固定上游回归目标，使用原 oracle。上一轮普通怪物攻击独立 CI #94 已通过。
