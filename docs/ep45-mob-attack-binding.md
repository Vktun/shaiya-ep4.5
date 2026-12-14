# 原版怪物普通攻击与真实伤害组装

RetainedMobAttacks 接入 NativeMobZone 的攻击 owner，校验同一 zone / WorldAssets / raw catalog / MicrosoftRandom / stack / AI return owner。每次普通攻击按实际 mob 和目标 session 获取真实依赖，复用 VerticalMobsNormalAttackComposition、VerticalMobsLiveHitTailWorld、VerticalMobsUserDamageSceneWorld、VerticalMobsOrdinaryUserDeath 及 VerticalMobsBoundDefenseOptions。原版 hit/miss、暴击、HP/SP/MP、耐久、格挡、减伤、反伤、优先广播和普通死亡协调均来自固定上游，不自写公式，也没有第二攻击循环。目标 session 使用真实 registry 和 admission pass；mob 仍由原 frame retention pin 保留。

边界：必须提供实际 ActorScene、Actor 自身的 CDamage ledger 写入（当前固定 Actor 公开 damage_ledger() 只读，尚缺安全的写入桥；禁止 const_cast、独立 ledger 或 scalar damage 代替 triple damage）、真实反伤 Damage、死亡世界、物品附加效果、原始日志名与格挡技能 owner。普通死亡协调对未恢复的 PvP credit 显式失败。技能攻击及非普通攻击继续交实际 other provider，不代表已完成。所有回调不得破坏正在使用的 mob/actor/zone；admission pass 不是 zone pin。未完成运行时 resolver 和这些 provider，未运行授权编译、客户端和 SQL 联调。新增源文件进入授权 whole-archive 构建。

授权回归新增固定上游 vertical_mobs、vertical_mobs_actor、vertical_mobs_cursor、mob_ai_states_combat、mob_targeting_lifecycle_death 五组目标，参数与固定上游 CMake 一致。未运行授权构建；这些测试不替代新 RetainedMobAttacks 实例的集成测试。上一轮怪物调度独立 CI #93 (49273012424) 已通过。