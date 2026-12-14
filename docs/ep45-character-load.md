# WORLD-007 — 完整角色加载及持久化恢复检查

本轮新增 ep45-character-check，复用固定上游 Players、Characters、vertical_entry_select_persisted 和 InventoryReplicaPool。真实原版 0104 角色选择逻辑校验国家、角色槽、重命名、删除等待与一次性选择 latch；通过 Players 再核对 SQL 角色归属并加载角色快照，恢复 DB-agent 持久化 replica（含产品数据）。不自行计算原版战斗数值，不构造虚假的客户端成功包。

## 使用前提

确认上游及游戏资源使用授权。仅使用本地、可丢弃的 SQL Server 测试实例和已确认属于测试账号的 UserUID / CharID；不得连接生产库。SQL 的本机地址不是隔离证明。原版过程可能更新 JoinDate、初始化世界日历、消费礼物通知；程序尝试在同一连接开启事务并在结束后回滚，但不能保证未知原版过程没有自行提交、跨连接或外部副作用，所以不能当作只读工具使用。先备份或复制数据库。需包含原版过程所依赖的相关库（例如产品/计费库），不能只准备三个核心库。

## 编译与执行

```bash
git submodule update --init -- references/core/Eternity
cmake -S src/server/login_compat -B build/login-compat -G Ninja -DEP45_AUTHORIZED_REFERENCE=ON
cmake --build build/login-compat --target ep45-character-check --parallel 2
python3 tests/test_character_check_cli.py build/login-compat/ep45-character-check -v
# 配置 ETERNITY_DB_*（仅本地专用测试实例）
# 替换为真实测试身份，不使用任意或猜测的编号
build/login-compat/ep45-character-check --disposable-sql-test USER_UID CHAR_ID /path/to/Data/Map.ini 1
```

程序校验 UID、CharID、游戏账号、角色归属、地图配置与等级范围；恢复实际快照和 replica，报告装备/背包、仓库、技能、任务、效果及 catalog 数量和诊断数，不输出账户名、密码、原始行内容。地图坐标范围异常或上游社会数据加载警告会以失败退出，不自动纠正。资源与 SQL 数据均来自本地文件和数据库，未提供任何真实资源时不能执行真实集成测试。

## 下一步在线集成

使用现有 VerticalSelectionSqlLoader、VerticalOwnedSelection 和 roster_world_serialized_factory，把异步快照与 replica 绑定到真实世界会话所有者；必须让 world executor、持久化资源、池、会话和 transport lease 在断线和保存 drain 前继续存活。ActorLoadPipeline 的装备/被动/效果/billing 顺序以及 WorldAdmission 的实际 zone 注册需要真实场景与服务，不使用空实现。当前隔离 roster 服务仍不启用进入地图。

授权参考链接工作流新增 character-check 编译及无效参数测试；真实 SQL 加载与客户端入图未完成。

## 严格恢复诊断与 Actor 前置定义检查

持久化 restore 会根据缓存重新生成 snapshot.items/bank，因此简单比较二者数量不能发现原始 SQL 行在分配、槽位检查或溢出时被丢弃。本轮直接比较保留的原始 Items/Bank 过程行、恢复后快照与 replica（UID、类型、槽位、数量、品质、宝石、craft、make type、时间），核对核心、已学技能、持续效果、活动/完成任务。严格验收仅接受干净测试角色；原版可能合法处理的重复槽位重定位也会被标记为需另行诊断，不改变在线恢复逻辑。增加真实 WorldAssets 加载及库存物品/已学技能定义存在检查，为 ActorLoadPipeline 做前置核查；尚未创建 Actor、执行装备/被动/效果/billing 阶段或入图。授权 fixture 覆盖原始行丢失、物品内容差异、任务缺失。真实 SQL 和授权链接仍待执行。

## 离线 Actor 四阶段初始化

新增显式离线测试模式：

```bash
build/login-compat/ep45-character-check --disposable-actor-test USER_UID CHAR_ID /path/to/Data/Map.ini 1
```

优先用上一阶段创建的测试角色，要求已经选定阵营、无公会、无持久化效果。使用真实 WorldAssets、VerticalSessionCharacter、GroundItemPool 和 ActorLoadPipeline 的 equipment/passive/effects/billing 四阶段；显式采用无祝福、billing=0、固定时钟的测试条件。严格核对实际物品池、角色身份、资金、等级、装备数据库品质、资源上限、任务定义及快捷栏，销毁后检查所有分配物品已归还。仅离线测试场景，记录 self 封包但不发送，任何需要真实场景、持续效果 DB 或战斗的操作使测试失败。不是完整在线 Actor 组装，不覆盖有增益/公会角色或实际数值与原版程序的独立对照。

此模式仍可能执行原版加载副作用，仅在授权可丢弃 SQL 库运行；尽力回滚而非承诺只读。授权 CI 仅增加非法参数回归检查；真实 Actor 初始化、SQL 与链接未执行。

## 持续效果初始化专项测试

保留并行提交 2cb0d83 的真实 SQL 离线 actor 模式（无持久化效果/无公会）。新增 ep45-actor-effect-restore-test，使用明确的合成技能及属性记录，在实际 VerticalSessionCharacter/ActorLoadPipeline 中验证尚存效果、离线过期效果的 0902 删除意图、初始化阶段顺序、提前 release 拒绝、被动与持续效果 HP 叠加、最终资源限制及销毁时效果 ID 释放。场景仅记录意图，不发送 SQL 或网络；所有未预期在线动作判失败。测试数值不是游戏平衡定义。授权 CI 增加该目标；尚未编译或执行，不代表真实效果持久化或在线 Actor 成功。
