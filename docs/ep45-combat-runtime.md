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
