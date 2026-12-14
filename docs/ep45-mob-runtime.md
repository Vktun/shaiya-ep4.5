# WORLD-008D — 怪物池与持续技能运行时

新增 mob_runtime_owner：实际共享 MobDamagePool、MobAppliedSkillPool、MobAppliedSkillsRuntime、MobPool。目录通过 shared_ptr 保留，不在怪物存在时替换；AI/技能端口、RNG 和时钟由真实 world owner 提供。调用者显式传入对象管理器的 mob/skill counter 初值。没有自行修改原版伤害、AI 或刷新算法。

## 接入

从已验证的原版 MobTargetingBindingCatalog 及实际 AI/技能服务构造 make_mob_runtime。将返回的 dependencies、init 分别传给 ZoneInputs.mob_dependencies、mob_init；以同一 pool 创建 make_zone_inputs 并将该 pool 移交 RootInputs.mob_pool。保留实际 catalog、AI 后端及场景服务直到所有怪物及技能记录释放。

MobPool 本身保留原版分配、复用、ID、伤害记录与 AI 回收行为；适配器只负责共享所有权和真实回调。回调应遵守原版串行及 noexcept 清理要求，不能把缺失 Lua、编译 AI 或 combat provider 当成功。尚未绑定真实 AI 后端或生成在线怪物。

## 验证

授权 reference-link 工作流新增 ep45-mob-runtime-test。合成 fixture 使用实际怪物/技能/伤害池，验证缺少 provider 拒绝、分配、伤害记录、重新分配时 ID 递增、技能绑定不重复及 AI/栈/Lua 释放回调。fixture 不运行实际 AI 或战斗。本轮尚未执行授权构建；真实 SQL、资源、场景广播及怪物 AI 实测仍是阻塞项。
