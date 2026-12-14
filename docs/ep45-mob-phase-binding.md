# 原版怪物 idle / attack 调度绑定

基于固定 Eternity 9388749c5ceade45b2bf53ed12ec21dd8ad56579。NativeMobZone 使用真实 RuntimeZone、WorldAssets、共享原版 MicrosoftRandom 和 MobInitPorts，构造 VerticalMobsNativeZoneIdle；攻击使用 vertical_mobs_native_zone_attack，原版目标、追击、回家、攻击扫描与技能派发由上游函数及真实下游 owner 决定。没有重新设计 AI 或数值。

NativeMobPhase 同时负责 idle 与 attack 入口。compose_scheduled_root 强制使用同一 MobPool，并通过 Frame 装饰器把既有攻击、技能与效果阶段的怪物保留调用接入同一 retention provider；其他角色、NPC、effect 操作继续由现有真实 provider 执行。原版 500ms attack / 1000ms idle cadence 仍由上游 root 实现，死亡清理、respawn、linked group、trap 顺序不改。禁止额外循环。当前 root provider 需要构造该绑定。

运行时前提：每个 active zone 由真实 owner 保存单一 NativeMobZone，在 zone/grid 释放或复用前销毁；resolve 只取得引用，不能创建/修改世界状态。共享 MobInitPorts、raw definition catalog、AI stack/configured FSM、Lua、target retention、attack/skill/heal/debuff/return、trap、linked world 仍必须实际组装。MobPool::is_prepared 只是校验而非 pin，retain 必须阻止实际回收/复用且不改变成员。没有构造假 pin 或默认 AI。尚未完成普通攻击真实伤害和玩家死亡等全链路联调。

新增代码进入 ep45-live-world 的授权 whole-archive 构建。尚未运行授权编译或真实客户端验证；独立 CI #90 已通过。装备穿戴仍阻塞于原版取证及同 Actor 原子物品移位，不以其他实现替代。
