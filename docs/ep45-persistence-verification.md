# WORLD-014 — 保存 / 重登数据库证据

新增独立 SELECT-only 验收工具，不调用 Players::load 或原版存储过程，避免 JoinDate、礼物等读取副作用。使用专用本地 SQL Server 及仅有 SELECT 权限的 EP45_AUDIT_USER / EP45_AUDIT_PASSWORD，需安装 pyodbc 与对应 SQL Server ODBC driver。EP45_AUDIT_HOST 默认为 127.0.0.1，EP45_AUDIT_PORT 默认为 1433，EP45_AUDIT_DRIVER 默认为 ODBC Driver 18 for SQL Server。务必验证数据库表/列契约；缺失列或表会失败，不自动补造。

## 验收步骤

1. 关闭测试账号所有连接和写入生产者，在原版客户端操作前 capture baseline。
2. 明确记录至少一项实际应变化的 core 字段（如移动后的 PosX/PosZ），提前保存 expected.json；不是从事后 SQL 数据生成预期。
3. 真实客户端操作并退出；待保存及 DB drain 完成，capture after。
4. 用同一账号重新登录，确认客户端数据；无额外游戏操作后退出并 drain，capture relog。
5. 运行 verify，检查预期变化、要求不变的集合及 after/relog 的所有已审计数据。

```bash
python3 scripts/verify_character_persistence.py capture --isolated-quiescent-test --account 42 --character 123 --server 1 --output before.json
# 同参数，分别采集 after.json、relog.json
python3 scripts/verify_character_persistence.py verify --before before.json --after after.json --relog relog.json --expected expected.json
```

示例 expected.json（数字仅为占位，必须换成实际计划值）：

```json
{"core":{"PosX":{"value":120.0,"tolerance":0.001},"PosZ":{"value":80.0,"tolerance":0.001}},"unchanged_groups":["inventory","bank","skills","quests"]}
```

快照使用固定角色/账号过滤，保存数值与集合行数/顺序无关的 SHA256 摘要，保留重复行；以 0600 新文件保存，不覆盖。包含选定属性及地图坐标，仍属于私人游戏数据。每次采集须确保整个测试账号静止且无其它写入（分段 SELECT 不是跨表原子快照）；账号级集合包含该账号各 server 的行。不要将文件提交仓库。技能时效、消耗品及任务如果在重登期间正常变化，也会导致严格比较失败，应选择无这些变化的测试用例或单独调查差异。

当前只验证已列出的核心与集合；持续效果、已完成任务、好友、商城、SQL commit/rollback 原子性和客户端实际显示不在该工具覆盖范围。摘要只能证明指定集合是否改变，不能验证每项变化的业务正确性。不得用三份相同快照或 0302 ACK 代替真实写入证据。实际 SQL/客户端未提供，未运行本验收；独立 CI 仅测试比较逻辑与文件权限。

## v2 严格验收

未显式列入 core 的所有审计字段、未显式列入 groups 的所有集合都必须与 baseline 一致，不再仅检查 unchanged_groups。允许预期集合变化时必须提供独立准备的 count 与 sha256；禁止使用 after 反推预期。空集合摘要也包含列结构，因此 v1 快照不可混用，必须重新采集。仅比较原版数据的静止测试，不改变游戏逻辑。
