# WORLD — 地面物品拾取与主动丢弃

在 MovementBinding 的唯一 gameplay dispatcher 中接入 0205 / 0206；其余 opcode 交给既有 Other dispatcher，不重复执行。MovementInputs.inventory 必须提供真实 ResolveInventoryInputs，不能缺省为空实现。

- 0205：同一 Actor、已安装的 VerticalQuestSession、WorldAssets.item_quests、当前 RuntimeZone.items、共享 GroundItemPool，组合 VerticalQuestPickupWorld 后执行 vertical_inventory_guarded_pickup_request。
- 0206：使用实际 ItemDropWorld 和同一池，执行 vertical_inventory_guarded_drop_request。沿用原版交换取消、商店结束、背包及地面物品协议，禁止伪造成功回复。
- 保留原版 DB Agent 的 bag 0..5 存储边界；非金币拾取超过 max_bags=5 或主动丢弃越界受上游 guard 保护。此为 native 安全兼容约束，不是原版玩法扩展。
- strand、registry、zone、Actor、map catalog、角色 session identity 验证；拒绝同会话库存请求重入，原版前置回调后再验证。resolver 必须保留真实 zone、角色、池和传输 owner，不可回收或替换这些对象。异常不意味着已经发生的副作用回滚。
- 现有 SQL/DB-agent transport、拾取/丢弃 world services 及实际共享池仍须由启动 composition 提供；未完成装备穿脱、真实 SQL 回读、客户端验收。截断包在本 adapter 抛异常，由既有会话失败机制处理。
- 授权 verify 增加 inventory、item_pick、vertical_inventory 回归及固定 upstream oracle 参数，覆盖原版物品及金币、拾取/丢弃、DB bag boundary 等。尚未执行授权构建，也没有本 adapter 的真实会话联调。上一轮掉落独立 CI 49244037160 已通过。

## 主动丢弃持久化保护

0206 继续使用原版 guarded drop / Actor::drop_item；新增 DropReplicaGuard，将 0702 送到同一 session save binding，而不是由任意 drop delegate 自行写 DB。原版取消交换及结束商店后、实际扣减前验证 source UID/count、真实共享池、canonical definition、Actor mirror 与 DB replica。原版完成整件移出或部分扣减后，核验 0702 account/slot/count、Actor 剩余项，在 save mutex 下调用实际 save->apply，核验 DB 剩余及 UID。禁止重复发包；保持原 dirty/deletion markers，不直接提交 SQL。使用 admission pass 保留会话；发布地面物品失败显式报错，仍由真实 provider 负责物品未发布时的所有权与故障恢复，不能盲目重试或宣称回滚。

本轮不实现 bag0 装备丢弃、同角色装备移位或完整装备资格；原版函数取证仍需授权环境。新增授权测试 ep45-drop-replica-guard-test 覆盖整件/部分扣减、错误 UID/位置/账户、错误剩余量及重复发包。授权编译和真实客户端/SQL 未执行；独立 CI #88 已通过。
