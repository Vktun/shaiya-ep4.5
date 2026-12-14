# WORLD — 地面物品拾取与主动丢弃

在 MovementBinding 的唯一 gameplay dispatcher 中接入 0205 / 0206；其余 opcode 交给既有 Other dispatcher，不重复执行。MovementInputs.inventory 必须提供真实 ResolveInventoryInputs，不能缺省为空实现。

- 0205：同一 Actor、已安装的 VerticalQuestSession、WorldAssets.item_quests、当前 RuntimeZone.items、共享 GroundItemPool，组合 VerticalQuestPickupWorld 后执行 vertical_inventory_guarded_pickup_request。
- 0206：使用实际 ItemDropWorld 和同一池，执行 vertical_inventory_guarded_drop_request。沿用原版交换取消、商店结束、背包及地面物品协议，禁止伪造成功回复。
- 保留原版 DB Agent 的 bag 0..5 存储边界；非金币拾取超过 max_bags=5 或主动丢弃越界受上游 guard 保护。此为 native 安全兼容约束，不是原版玩法扩展。
- strand、registry、zone、Actor、map catalog、角色 session identity 验证；拒绝同会话库存请求重入，原版前置回调后再验证。resolver 必须保留真实 zone、角色、池和传输 owner，不可回收或替换这些对象。异常不意味着已经发生的副作用回滚。
- 现有 SQL/DB-agent transport、拾取/丢弃 world services 及实际共享池仍须由启动 composition 提供；未完成装备穿脱、真实 SQL 回读、客户端验收。截断包在本 adapter 抛异常，由既有会话失败机制处理。
- 授权 verify 增加 inventory、item_pick、vertical_inventory 回归及固定 upstream oracle 参数，覆盖原版物品及金币、拾取/丢弃、DB bag boundary 等。尚未执行授权构建，也没有本 adapter 的真实会话联调。上一轮掉落独立 CI 49244037160 已通过。
