# WORLD — 装备感知普通攻击接入边界

固定上游 Eternity 9388749c5ceade45b2bf53ed12ec21dd8ad56579 的 vertical_combat_scheduler_zone / vertical_combat_scheduler_equipment 已包含原版 UpdateAttack 顺序：解除变形后重新读取 bag0 slot5 武器、目标/范围、原版攻击速度、移动取消、技能分支与普通攻击。不得重写伤害、掉落、死亡或经验公式；原版授权仍待核实。新 poll_equipment_attack_zone 只作所有权绑定，直接调用该入口，不复制实现。

同一 world strand、真实 RuntimeZone (主地图/副本)、原版 frame tick；调用者必须持有实际 zone lease。每次上游 retain 回调从同一 SessionOwner registry 保留实际会话，检查 Actor、账号、location4、zone 指针、同一 ZoneUsers 成员，再获取真实 per-session scheduler 与依赖 lease。两者保留至上游完整攻击返回；resolver 必须只查所有权，不执行攻击/改变状态。缺失服务立即失败，不安装空伤害、假击杀或固定经验。具体 VerticalCombatTargetSchedulerWorld、VerticalCombatEquippedNormalWorld、技能、PvP、伤害/死亡及目标池等所有者仍需实际组装，调用者必须验证同一所有权和序列化。

## 关键阻塞：不能直接接到当前 WorldRoot 攻击相位

固定 world_primary_user_attack_phase.hpp 的 WorldPrimaryUserAttackPhase 硬编码 mob_combat_scheduler_zone，它要求提前提供 MobCombatSchedulerBindings；当前实际装备感知 vertical_combat_scheduler_zone 则调用 vertical_combat_scheduler_equipment，在 remove_mob_transform 后更新武器存在状态。后者的 adapter 不能经由前者的 MobCombatSchedulerActorWorld::remove_mob_transform final 方法安全插入。不能以预取 weapon_present 替代，也不能在原有100ms相位之外再跑一次攻击。当前新增函数未接入 compose_scheduled_root，不修改调度节奏。需在得到授权后使用上游明确提供的装备感知相位接口或经验证的最小上游修复，再将其接入唯一真实相位；本仓库 references 保持不变。

授权构建增加 ep45-reference-combat-scheduler-test，直接编译固定上游现有 tests/vertical_combat_scheduler_unit.cpp（不复制源文件），复用其真实 Actor、装备变更、范围、技能及攻击测试；该目标尚未获授权执行。whole-archive link-check 包含本轮 adapter，但未执行授权链接。独立 CI 不会验证攻击。真实 SQL、原版客户端、完整运行时 providers 尚未联调。
