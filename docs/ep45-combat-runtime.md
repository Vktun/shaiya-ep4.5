# WORLD — 单一真实战斗上下文组装

依据固定 Eternity 9388749c5ceade45b2bf53ed12ec21dd8ad56579 的公开接口（vertical_combat_retarget.hpp、vertical_combat_item_option_bound.hpp、vertical_combat_scheduler_target.hpp、vertical_combat_range.hpp、vertical_combat_view.hpp），通过本仓库授权门禁引用，未复制上游实现。许可仍待核实。

make_combat_resolver 将实际 ResolveCombatInputs 适配为 WorldScheduleInputs.user_attack 所需的 ResolveCombatWorld。每次 retained zone attack poll 建立一个短生命周期 Graph：同一会话 Actor / party_user / motion，实际 ZoneUsers/ZoneMobs，原始 WorldAssets item 与 mob runtime catalog，实际原始 mob definition record，已有 RNG、元素表、距离表、共享时钟及 FSM。验证 actor、会话、location4、当前 zone、地图 catalog 与 learned-skill actor 一致性，不建立影子坐标、伤害账本或队伍。

- Hits 复用 VerticalCombatAggroExServices，包括 CMob::Damage、现有 party credit、retarget、实际死亡事件及 MobDeathWorld 调用；原始 mob 记录需与实际模板匹配。
- Normal 复用 VerticalCombatItemOptionNormalWorld：正常武器、命中、伤害、耐久、睡眠、掉血、优先范围广播、目标及物品附加效果。
- Scheduler 复用 VerticalCombatTargetSchedulerWorld 的实际同区域目标、范围和技能协调。PvP、技能完整目标条件、普通移动取消服务仍是明确真实 provider。
- bind_skills 必须组装实际技能与物品选项，使用此 Graph 的 hit/range/view/targeting/passive 以及同一 learned-skill runtime；不得保留借用到 poll 结束之后。
- alias shared_ptr 保留完整 Graph 直至上游攻击返回。禁止跨地图切换、断线或角色替换缓存；调用者仍需 pin 实际 zone 及其目标/队伍资源并禁止不安全重入回收。

尚缺具体 MobDeathWorld（经验实际发放、掉落、任务、祭坛、死亡日志）、技能/物品选项 owner、FSM/log、PvP 以及完整原始数值与服务端启动提供者。此工厂不替代这些服务，不添加空实现，不是完整攻击服务器。保留既有 unique frame phase。

授权构建追加固定上游 combat-hit、live-damage、retarget、mob-death regression 目标，直接引用只读源码与 oracle 文件，不拷贝其实现或测试。新增 Graph 进入 whole-archive 链接并 static_assert 检查三种 adapter 为 concrete；授权编译及测试仍未运行。上一轮独立世界相位 CI 49241830789 与 49241830812 均通过。真实客户端、SQL 与战斗尚未验收。
