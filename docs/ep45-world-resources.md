# 统一世界资源启动阶段

WorldResources::load 使用同一个 WorldAssets/ServerMaps、原版 SQL Mobs/MobSkills/MobItems/Items、SequenceItemCreate.ini、创建规则，构造同一原版目录、共享物品/尸体/NPC池、MicrosoftRandom、ItemIds及角色选择 replica pools。ItemIds 的 clock 由 deleter 保留，所有创建/掉落/任务应使用同一实例；item_start_id 仅调用原版 SetStartID 语义，不宣称已避免跨进程 UID 冲突。当前还未将该 owner 装进实际 SessionOwner/WorldRoot 或替换 roster-only 入口。资源对象须跨全部会话与地图生命周期保留。明确提供 MobMaxID_R、mob skill 原版 MaxID 分配值及真实管理器 seed/server byte，不用行数猜测。严格拒绝异常 sequence 配置（host 启动门禁，不改变原版有效配置规则）。SQL 仅本机 PS_GameDefs。

授权构建后在隔离环境运行：
```bash
build/login-compat/ep45-world-resource-check --authorized-reference \
  /path/to/Data/Map.ini MOB_MAX MOB_SKILL_MAX ITEM_SERVER ITEM_START OBJECT_SERIAL RNG_SEED
```
上述大写值为必须从实际环境取得的参数，不是示例默认值。只检查资源加载，不监听、不发布 realm、不执行战斗；未运行真实 SQL、授权编译及检查入口。授权 verify 增加缺少参数拒绝测试。下一步组装 SessionOwner ports、world/DB executors、实际场景/AI及保存服务；仍缺 Actor 三分量伤害账本写入口及装备取证，不使用伪服务。
