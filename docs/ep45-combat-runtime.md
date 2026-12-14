# WORLD — 单一真实战斗上下文组装

依据固定 Eternity 9388749c5ceade45b2bf53ed12ec21dd8ad56579 的公开接口（vertical_combat_retarget.hpp、vertical_combat_item_option_bound.hpp、vertical_combat_scheduler_target.hpp、vertical_combat_range.hpp、vertical_combat_view.hpp），通过本仓库授权门禁引用，未复制上游实现。许可仍待核实。

make_combat_resolver 将实际 ResolveCombatInputs 适配为 WorldScheduleInputs.user_attack 所需的 ResolveCombatWorld。每次 retained zone attack poll 建立一个短生命周期 Graph：同一会话 Actor / party_user / motion，实际 ZoneUsers/ZoneMobs，原始 WorldAssets item 与 mob runtime catalog，实际原始 mob definition record，已有 RNG、元素表、距离表、共享时钟及 FSM。验证 actor、会话、location4、当前 zone、地图 catalog 与 learned-skill actor 一致性，不建立影子坐标、伤害账本或队伍。

- Hits 复用 VerticalCombatAggroExServices，包括 CMob::Damage、现有 party credit、retarget、实际死亡事件及 MobDeathWorld 调用；原始 mob 记录需与实际模板匹配。
- Normal 复用 VerticalCombatItemOptionNormalWorld：正常武器、命中、伤害、耐久、睡眠、掉血、优先范围广播、目标及物品附加效果。
- Scheduler 复用 VerticalCombatTargetSchedulerWorld 的实际同区域目标、范围和技能协调。PvP、技能完整目标条件、普通移动取消服务仍是明确真实 provider。
- bind_skills 必须组装实际技能与物品选项，使用此 Graph 的 hit/range/view/targeting/passive 以及同一 learned-skill runtime；不得保留借用到 poll 结束之后。
- alias shared_ptr 保留完整 Graph 直至上游攻击返回。禁止跨地图切换、断线或角色替换缓存；调用者仍需 pin 实际 zone 及其目标/队伍资源并禁止不安全重入回收。

尚缺完整具体 MobDeathWorld（真实经验 owner、队伍/掉落、祭坛、死亡日志）、技能/物品选项 owner、FSM/log、PvP 以及完整原始数值与服务端启动提供者。此工厂不替代这些服务，不添加空实现，不是完整攻击服务器。保留既有 unique frame phase。

授权构建追加固定上游 combat-hit、live-damage、retarget、mob-death regression 目标，直接引用只读源码与 oracle 文件，不拷贝其实现或测试。新增 Graph 进入 whole-archive 链接并 static_assert 检查三种 adapter 为 concrete；授权编译及测试仍未运行。上一轮独立世界相位 CI 49241830789 与 49241830812 均通过。真实客户端、SQL 与战斗尚未验收。

## 怪物死亡奖励绑定

`CombatRuntimeInputs.death` 现在要求 `MobRewardWorld`：固定其经验与任务击杀两个 final 回调，其他死亡服务仍为抽象接口，由真实世界 owner 实现。上游 `mob_death` 保留唯一调用顺序、经验公式、组队分配和死亡判定。

- 经验：通过真实会话注册表核对 Actor、account、country、已入图状态以及 death-user projection；由 resolver 提供同一角色的可变 PlayerCore、经验 transport、实时选项。调用上游 Actor::gain_experience，固定 skip_modifiers=false，随后从实际 core 刷新 level projection。禁止使用登录时的不可变快照作为实时 core。
- 任务：通过同一已安装的 VerticalQuestSession 调用 kill_mob，使用真实 MobQuestLinks，保留上游任务计数、完成、DB 和客户端消息顺序。
- 剩余抽象服务（死亡广播、查找、队伍锁和范围、掉落、祭坛、日志、效果清理）仍须真实绑定，无空实现、无固定经验或随机替代掉落。所有借用数据必须在整个同步死亡回调期间保留；禁止中途重入回收。奖励有副作用，不支持异常后盲目重试。
- 验收待办：授权编译；单人击杀、队伍多人分配、升级后的 level 投影、任务完成、拒绝外来或过期 projection、真实掉落与死亡日志，以及真实客户端/SQL 回读。现有独立 CI 不覆盖本授权代码；本次未执行授权验证。

## 死亡奖励验收扩展

保留并行提交 c2d5cfe 的 MobRewardWorld。奖励前补充实际 ZoneUsers 中 Actor 指针一致性检查，不能只凭会话 registry 与 admission location 判断在线地图归属。授权 verify 脚本直接复用固定上游 experience_award、mob_quests、vertical_quests、mob_drops_range_delivery、mob_drops_delivery_bridge、zone_mob_deaths 六个测试及其原始 oracle，构建和执行均在显式授权路径。此为新增回归门禁，不等同本地 MobRewardWorld 全量测试，更不代表真实队伍、掉落、经验与任务闭环已经运行；尚未执行授权构建。

## 怪物物品与金币掉落绑定

`MobRewardWorld::drop_items` 已固定调用 `run_mob_loot`，由实际世界提供 `resolve_loot`。直接复用固定 Eternity 的 mob_drops.hpp / mob_drops_delivery.hpp / mob_drops_range.hpp，未复制上游实现。

- MobLootTables 从同一个 WorldAssets 的原始 usp_Read_MobItems_R 结果加载十槽数据；MobMaxID_R + 1 由真实定义 owner 提供，拒绝非法行，不使用猜测掉落表。该表应在世界启动时加载一次；当前实现没有在线重载。
- mob_loot 使用共享原版 RandomSource、同一只 MobRuntime 的 drop_random、共享 MobDropCatalog 限制与 sequence 数据。保留原始概率单位、任务物品条件、金币和掉落顺序；不额外掷骰。
- deliver_mob_drop 使用实际共享 GroundItemPool、同一 RuntimeZone.items、原版 UID/日志/Actor inventory provider。沿用上游队伍分配、物品生成与地面广播；place_mob_drop_money 执行实际地面金币生成。若地面几何拒绝，释放上游返回的未链接对象并报错，不假装成功，也不可盲目重试整个死亡操作。
- 对死亡用户与掉落用户、怪物模板与实际 zone、队伍成员顺序做一致性验证。队伍 cursor 必须是原始持久投影，禁止每次击杀重建；死亡回调中的锁和生命周期必须保持。当前成员不一致直接拒绝，需授权联调验证。
- 尚需实际 MobLootRuntimeInputs resolver、原始 item grade/sequence catalog 初始化与更新、原始金币及任务物品字段、实际 quest eligibility / guild / money / UID / log owner、完整死亡广播和祭坛服务。真实客户端拾取及 SQL 回读未执行。
- 已有并行提交 29bc218 的上游 range/delivery、delivery bridge 等授权测试门禁继续保留；独立 CI #71 已通过，但新掉落代码仍须授权编译和实际资源联调。

## 掉落目录与物品交付

并行提交 7a67cd8 已将 mob_loot、deliver_mob_drop、place_mob_drop_money 接入 MobRewardWorld。后续 MobLootCatalogOwner 从同一 WorldAssets 的 Items SQL 结果加载固定上游 MobDropCatalogDefinitions，继承 canonical ItemDefinition 的 quest_start 标记，保留原始目录条目、grade/limit 状态及序列掉落配置。直接调用 initialize_mob_drop_catalog 和 MobDropSequenceConfiguration，不重写概率或限制。调用者需在世界 executor 停止时构造一次，并跨全部死亡回调共享同一 owner、catalog lock 与 RNG；不能逐次重建。run_mob_loot 拒绝与 MobLootTables 不同 WorldAssets 的目录，并用同一 owner 处理任务物品和 grade/sequence 查询。仍缺正式启动组装、真实 SequenceItemCreate.ini、实际 loot projections、UID/clock、背包持久化及日志 provider。授权构建和真实数据未执行；此变更不证明掉落可玩。

授权验收额外引用固定上游 mob_drops_catalog 与 mob_drops_sequence 两组 oracle 测试；未执行授权构建。

## 共享物品身份与保存验收

保留并行提交 54fc7b6 的拾取/丢弃分发与 103f2f8 的原版库存 oracle。MobDropIdentityServices 固定掉落创建的 canonical ItemDefinition、真实 make_time 及共享 ItemIds::raw_next；原版创建函数仍只加一次 server_id。run_mob_loot 在任何 RNG/物品分配前检查同一 WorldAssets、GroundItemPool 与 server_id。调用方仍需提供同一世界的 ItemIds、真实时钟、背包 recipient 与 log 服务，且确保交易、任务、拾取等使用同一物品池及 UID owner；此适配不自行创建生成器、不证明该组装已经存在。新增五组授权验收目标：item_ids、inventory_save、inventory_replica_flow、vertical_world_inventory_session、vertical_world_inventory_quest，引用固定上游测试及原始 oracle。未执行授权构建，实际持久化与重登仍待验证。

## 武器与盾牌技能资格

固定上游 user_skill_runtime_equipment.hpp 已恢复原版资源、武器/盾牌、技能准备顺序及原版拒绝包。RetainedSkillEligibilityServices 复用其 final eligibility；SkillCombatOwners.use 不再接受任意 UserSkillUseServices。CombatRuntimeInputs 必须提供实际角色恢复、拾取及掉落共享的 GroundItemPool，checked_skills 核对同一 Actor、WorldAssets、pool。retained_skill_equipment 只借用 bag0 slot5/6 的实际对象；检查池 allocation、物品定义指针、槽位及镜像 UID，只有真正空槽才返回 nullptr。同步期间不得重入销毁物品；不修改属性、耐久、物品或客户端数据。

新增本仓库 skill_equipment_binding_test，检查空槽、镜像无对象、正常恢复的武器/盾牌、异池/异目录、UID 不一致及释放后不可见。授权脚本另执行原版 equipment、equipment_remove（含 Actor 模式）、user_skill_runtime_equipment oracle。尚未执行授权构建或这些测试。上一轮拾取/丢弃独立 CI #76 已通过。

注意：固定上游当前已具备初始化属性、装备移除属性及耐久计算，但本次未找到完整穿戴/卸下协议及其原版原子移位、职业/等级/模式限制、DB 070x 顺序证据。不得将 raw claim/release 当穿戴事务，也不猜测 opcode；该路径仍待取证与实现。启动所需实际技能效果、范围/ready、物品 option owner 尚未完整组装。

## 技能学习与 DB-agent 一致性绑定

新增 learn_retained_skill 供实际 gameplay dispatcher 调用，进入授权 whole-archive 链接。复用 UserSkillRuntime::learn，固定同一 session/Actor/zone、可变 PlayerCore 和现有 save binding，持有同一递归保存 mutex。检查 live learned slot / ID / level / skill points 与 CharacterReplica 一致，原版 0801 发往现有 binding.apply；在原版成功通知之前检查实际副本内容，防止 allocation failure 被 applied 掩盖。仍需实际学习请求分发、真实 passive/log/clock provider、正确 live core owner。原版分配失败扣点不退等行为不被替换；出现状态不一致直接报错，不能盲目重试或假称保存成功。新增四组固定上游 learn/persist/use/weapon wear oracle 验收目标。授权编译、实际调用与 SQL 重登未执行。

## 技能释放资格、距离及广播绑定

本轮 RetainedSkillCastServices 组合固定 Eternity 9388749 的 VerticalCombatCastEligibilityServices / VerticalCombatViewSkillServices，保持本仓库 canonical weapon/shield 检查作为唯一 eligibility 前缀。原版资源检查、准备及冷却顺序不改；范围、消耗、效果分派及施法广播交给上游同一 runtime/range/view 的现有服务，不重复执行 eligibility。SkillCombatOwners.use 要求此 concrete 类型，checked_skills 检查实际 graph 的 runtime/range/view 与 Actor/WorldAssets/pool；actions 由真实 provider 提供并通过 shared_ptr 保留，构造时上游检查 runtime identity。此处不声称 actions 内部所有借用均已验证，实际 hit/slot/party/record/log/effect provider 与 item-option owner 仍须组装并存活；不自动生成学习或释放请求 opcode。授权验收新增 cost、ready、attack、range 四组固定上游 oracle，编译 static_assert 检查 concrete 类型。未执行授权构建或真实客户端验收。

## 技能命中与物品触发共享 Graph

新增 skill_effect_binding.cpp，固定 bind_skills 只提供真实 SkillEffectPorts；make_retained_skill_effects 从当前战斗 Graph 直接组合固定上游 VerticalCombatSkillRuntimeDamage、VerticalCombatItemOptionSkillServices 和 VerticalCombatItemOptionBoundWorld，使用同一 runtime/RNG/element/zone/hit/range/view/targeting。普通攻击和技能攻击共用同一 item-option world，guard 必须别名实际 Actor 的递归标记；不引入第二次命中/伤害计算。上游处理命中、主/追加伤害、耐久、消耗、怪物状态及已绑定的效果路径。剩余用户/怪物技能效果、实际技能记录与槽位、队伍消耗、strike、FSM、jewel/level100 skill、玩家死亡仍需要真实 provider；不能把这些回调填成空实现。增加六组授权 oracle 回归入口及 concrete 编译检查；未执行授权构建或原版客户端测试。未实现新的技能 opcode、治疗或范围效果算法。

## 玩家技能连击与怪物状态归属

本轮固定 skill_effect_binding 的 Strike 与 Slots 为当前战斗 Graph 的成员。Strike 直接复用固定上游 VerticalCombatUserSelfDamageWorld，使用同一 view 和 SkillDefinitions 执行原版连击广播与自伤；剩余 PvP hit、forced death、range/range_select 由实际 provider 提供，先检查同一区域 Actor 指针，不伪造治疗/群体效果。Slots 包装实际原版技能槽 resolver，要求实际 zone mob、WorldAssets template、同一 catalog 和精确 SkillDefinition 指针；不能把客户端技能 ID 当 mob allocated slot。上游 MobAppliedSkillsCatalog 没有暴露自身 catalog accessor，必须由世界初始化保持同一 owner，当前不能独立证明此身份。原版 effect cycle 与 mob keep/expire 已由 WorldRoot 既有帧相位执行，不新增调度器。追加七组授权上游 oracle/生命周期回归入口（strike、timer、cycle、application、expiration、time_damage、catalog_lifecycle）；新增适配进入 whole-archive 并有 concrete static_assert，未获授权执行构建/测试。真实治疗入口、用户 Buff admission、完整范围选择、真实持续伤害/死亡与客户端仍待联调。
