# WORLD — 装备感知普通攻击接入边界

固定上游 Eternity 9388749c5ceade45b2bf53ed12ec21dd8ad56579 的 vertical_combat_scheduler_zone / vertical_combat_scheduler_equipment 已包含原版 UpdateAttack 顺序：解除变形后重新读取 bag0 slot5 武器、目标/范围、原版攻击速度、移动取消、技能分支与普通攻击。不得重写伤害、掉落、死亡或经验公式；原版授权仍待核实。新 poll_equipment_attack_zone 只作所有权绑定，直接调用该入口，不复制实现。

同一 world strand、真实 RuntimeZone (主地图/副本)、原版 frame tick；调用者必须持有实际 zone lease。每次上游 retain 回调从同一 SessionOwner registry 保留实际会话，检查 Actor、账号、location4、zone 指针、同一 ZoneUsers 成员，再获取真实 per-session scheduler 与依赖 lease。两者保留至上游完整攻击返回；resolver 必须只查所有权，不执行攻击/改变状态。缺失服务立即失败，不安装空伤害、假击杀或固定经验。具体 VerticalCombatTargetSchedulerWorld、VerticalCombatEquippedNormalWorld、技能、PvP、伤害/死亡及目标池等所有者仍需实际组装，调用者必须验证同一所有权和序列化。

## 关键阻塞：不能直接接到当前 WorldRoot 攻击相位

固定 world_primary_user_attack_phase.hpp 的 WorldPrimaryUserAttackPhase 硬编码 mob_combat_scheduler_zone，它要求提前提供 MobCombatSchedulerBindings；当前实际装备感知 vertical_combat_scheduler_zone 则调用 vertical_combat_scheduler_equipment，在 remove_mob_transform 后更新武器存在状态。后者的 adapter 不能经由前者的 MobCombatSchedulerActorWorld::remove_mob_transform final 方法安全插入。不能以预取 weapon_present 替代，也不能在原有100ms相位之外再跑一次攻击。当前新增函数未接入 compose_scheduled_root，不修改调度节奏。需在得到授权后使用上游明确提供的装备感知相位接口或经验证的最小上游修复，再将其接入唯一真实相位；本仓库 references 保持不变。

授权构建增加 ep45-reference-combat-scheduler-test，直接编译固定上游现有 tests/vertical_combat_scheduler_unit.cpp（不复制源文件），复用其真实 Actor、装备变更、范围、技能及攻击测试；该目标尚未获授权执行。whole-archive link-check 包含本轮 adapter，但未执行授权链接。独立 CI 不会验证攻击。真实 SQL、原版客户端、完整运行时 providers 尚未联调。

## 单一相位接入候选

compose_scheduled_root 现要求 ResolveCombatWorld，不再接受 legacy PrimaryUserAttackServices。由既有 Root driver 的 update 回调按公开 phase API 编排原有顺序，玩家攻击唯一入口 poll_equipment_attack_zone，100ms unsigned deadline 仅在完整攻击 pass 后推进。旧 phase 不绑定，旧 combined frame API 不可误用。其余 phase 自身计时及 DB/send driver 保留。Root driver 在 callback 前完成实际 FIFO promotion，ZoneSelector 成功 enqueue 后增加收据计数，callback 由累计 enqueue 减实际 pending_count 推导本帧 promotion dirty 标志；不维护第二地图列表，不再次 promote。前提：所有正常 instance enqueue 经过同一 selector，只有原 driver 晋升，外部不得直接操作 active/pending list；关闭 promotion 不进入正常 frame。收据倒退或 pending 越界即拒绝。独立测试覆盖相位顺序、100ms攻击、中断、不重复已执行攻击、dirty 条件及收据边界。仍待授权 whole-archive 构建及真实运行时/客户端差分，不能认定原版等价或可玩。

[真实战斗上下文工厂](ep45-combat-runtime.md) 已组装目标、距离、装备、伤害/死亡协调与仇恨现有组件；仍需具体奖励、技能及实际 runtime provider，不声称战斗完成。
