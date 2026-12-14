# EP45-002 / EP45-003 — SQL 元数据分阶段检查

本工具用于已恢复的本机专用、可丢弃 SQL Server；不创建账户、表或存储过程。使用 pyodbc 与 SQL Server ODBC Driver，沿用 EP45_AUDIT_HOST/PORT/DRIVER/USER/PASSWORD。建议仅给审计账号所需元数据可见性，不给写权限。通过 master 建立连接，依次读取指定数据库的 sys.tables、sys.columns、sys.procedures、sys.parameters；不读取实际用户行、不执行存储过程、不导出定义。

```bash
python3 scripts/check_sql_contract.py --isolated-test --stage login
python3 scripts/check_sql_contract.py --isolated-test --stage roster
python3 scripts/check_sql_contract.py --isolated-test --stage selection
```

login 检查独立账号绑定所需 Users_Master 两列，不依赖 MD5；roster 增加已核实的八个定义读取过程、角色列表/创建/阵营/删除及世界日历契约；selection 增加完整角色读取、物品、技能、任务、点数和其他已知过程。好友、黑名单和礼物通知为警告。参数数量包括调用中的常量与 OUTPUT 参数，不包括 RETURN；数量不匹配须人工核对默认参数与真实契约，不能自动改库。缺失对象也可能是元数据权限不足。

0 表示列和已检查的参数契约可见且匹配（metadata_passed_only）；1 表示缺项或不匹配；2 表示无法建立连接或工具异常。不证明过程返回列、实际权限、事务、安全性、地图资源、其他世界服务/保存过程或客户端兼容。完整 WorldAssets 及 PointItemStore 等更多依赖尚未纳入此检查；不可将此结果作为启动真实世界的充分条件。

独立 CI 使用合成元数据，覆盖缺失列、过程数量、OUTPUT、数据库不可见与无 MD5 场景。真实 SQL 实例及参考链接仍需授权和本地环境。
