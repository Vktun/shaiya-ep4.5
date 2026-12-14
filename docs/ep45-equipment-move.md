# EP4.5 — 装备移位事务证据及 DB guard

固定 Eternity 9388749c5ceade45b2bf53ed12ec21dd8ad56579 的 research/coverage/ps_game.tsv 定位原版 ps_game 函数：

| 地址 | 函数 | 当前证据 |
|---|---|---|
| 00468420 | CUser::PacketMaininterface | 部分原版 opcode 已恢复，尚无装备移位分支 oracle |
| 0045b450 | CUser::EnableEquipment | 540 bytes，未实现 |
| 0045b690 | CUser::ItemBagToBag | 2205 bytes，未实现 |
| 00454c70 | CUser::ItemEquipmentAdd | 属性计算已链接 |
| 004553c0 | CUser::ItemEquipmentRem | 移除属性已链接 |
| 00455d00 / 00455e20 | ItemEquipmentOptionAdd / Rem | 未实现 |
| 00408480 (ps_dbAgent) | CUser::PacketUserItem | InventoryReplica::apply 已还原 0703 |

0703 的 12 字节 DB-agent envelope：opcode WORD，account DWORD，source bag/slot/count，destination bag/slot/count。空目标直接移动；非空先写各自 count 再交换；原版可能释放 count=0 的移回源槽对象。不可从此 DB packet 反推客户端 opcode 或装备资格。

新增 guarded_replica_bag_move：使用实际角色 replica 和同一 save mutex，验证原始 0703、account/character、bag<6、slot<24、非同槽、预期源/目标 UID 和数量及重复 UID；仅支持整件移动和数量不变的交换。调用既有 replica.apply 并核验结果，保留原 dirty markers，绝不自行发 SQL 或清理保存状态。空目标的 count 字节依原有 DB 语义忽略。尚未接入 live equip handler，不是游戏侧原子事务，也不支持堆叠、拆分、合并或异常回滚。错误后不能盲目重试。

本地测试目标 ep45-bag-move-replica-test 检查合法移动、交换、UID 保存、dirty markers、错误账户/角色/位置、过期源、重复请求及合并拒绝。授权构建和测试尚未执行。

下一步需要经许可的原始函数体/执行 oracle：先验证 PacketMaininterface 对应客户端 opcode、精确长度和前置动作顺序；再验证 EnableEquipment 的职业/性别/等级/模式、单双手与槽位限制；ItemBagToBag 的交换/堆叠、装备 add/rem/option、0703 与 070c、客户端和日志顺序。不得使用 raw claim/release 模拟穿戴，也不得将 0703 直接暴露给客户端。
