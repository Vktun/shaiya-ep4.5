# 原版复活超时 / ExpDrop / bind point

RetainedSoulWorld 与真实 Actor、PlayerCore、保存 binding、WorldAssets、原版 RNG、party world、RetainedDeathLifecycle 相连。复用 vertical_combat_experience_drop（0045ad50），同 save mutex 校验角色与经验，原版 0602 由实际 save->apply 投递并核验，保留原版等级/经验保护、祝福减免及等级下限逻辑。复用 vertical_combat_map_bind / vertical_combat_zone_bind（00429360 / 004295a0）使用实际地图、阵营和位置；不猜复活点。

WorldScheduleInputs.rebirth 必须提供真实 resolver。bind_rebirth_timeout 替换 PrimaryFramePrefixServices 的唯一 update_actor_rebirth 回调，沿用原有 1000ms applied-skill pass；复用 VerticalCombatRecoverySoloSoulServices 的原版 UpdateRebirth（0048d240）及队伍/单人分支、原版 vehicle prefix、0305 日志、200000 tick deadline 元数据；不运行第二 recovery/effect loop。Ultimate 有复活 benefit 时由上游恢复一半资源；其余 item/logout 路径仍必须真实实现。没有安装未经验证的客户端复活 opcode。实际跨图/同图移动、日志、队伍、共享 RNG、角色 core、死亡元数据初始化、伤害账本写入仍需组装。失败不意味着回滚，禁止重复 ExpDrop。新增授权代码尚未编译，未运行真实 SQL 或客户端测试；上一轮死亡绑定独立 CI #97 已通过。
