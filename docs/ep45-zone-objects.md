# WORLD-008C — 地图对象池与地图服务

新增 zone_object_services，将实际 NPC、尸体、掉落物对象池与原有 MobZoneServices 连接。每个世界共享一套 ZoneObjectPools；NPC 使用已有 NpcPool 保持重用时的 ID，尸体使用 CorpsePool 与 WorldCorpses，掉落物使用 GroundItemPool。NPC 新 ID 由真实世界 ID 所有者提供（不猜测原版计数起点）；ID 分配失败时回收未入图的对象。

bind_zone_objects 为实际 RuntimeZone 返回 NPC、尸体及物品服务，广播、优先级、诊断和时钟转发给真实调用者；怪物服务必须由实际提供者返回，不安装空实现。make_zone_inputs 将原版 WorldAssets 的怪物、NPC、关联怪物配置和这些池连接至 MobZoneServicesInputs，同时保留 AI、技能运行时与其他依赖。仅接受已绑定 applied-skills runtime 的 MobPool；由现有 compose_root 接收同一 MobPool。外部 world owner 必须提供真实的怪物 AI、广播、ID、时钟和故障处理（实例队列由 compose_root 统一绑定），并在释放地图前清理活跃玩家、尸体和掉落物。

## 测试

获得参考工程使用许可后，运行手动 reference-link 工作流。该工作流编译 ep45-zone-objects-test，并使用合成 fixture 检查对象回收、NPC ID 保留、失败回收、共享池和广播/诊断转发。不执行原版 SQL 或完整地图启动。fixture mob service 仅存在测试文件中，任何实际调用都会拒绝，不作为生产实现。

当前尚未实际链接本库，也未创建 live RuntimeZone。下一阶段需接入真实广播/AI 和怪物池服务，以及 session owner 的 Actor/ZoneEntry 服务。原版玩法与数值保持不变。
