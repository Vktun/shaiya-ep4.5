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
