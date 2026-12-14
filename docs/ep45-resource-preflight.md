# EP45-002 — 原版资源与 SQL 预检

目标：在恢复数据库或启动服务之前，确认本地授权文件的基础布局。此工具只读，不复制资源、不启动 Docker、不连接 SQL、不修改 reference 子模块。报告仅表明文件存在、非空及可选哈希，不证明版本、完整性、许可或可玩性。

## 本地执行

```bash
mkdir -p .local
python3 scripts/preflight_ep45.py --backups /path/to/PSM_Data --server-data /path/to/Bin/Data --client /path/to/client --sha256 > .local/ep45-preflight.json
```

退出码 0 表示布局检查通过；1 表示缺项或错误。报告含文件名、大小、可选 SHA-256，不含文件正文；仍应保留本地，不要提交。

## 与固定上游对应的检查

- `PS_GameDefs`、`PS_GameData`、`PS_UserData`：已在上游 definitions、characters、accounts 源码确认引用。固定版本 database.py 的备份候选为无扩展名的 PS_/OMG_ 文件；.bak 必须单独核实，不自动重命名。三项只是核心预检，不是完整数据库清单。
- `Map.ini`、`NpcQuest.SData`、`Obelisk.ini`、`ItemEnchant.ini`、`KillStatus.SData`、`GuildHouse.ini` 和 Map/*.svmap：来自固定上游 README、集成测试及 research/protocol.md。采用 Linux 运行时的保守大小写检查；上游 data.py 可规范化 Map.ini 的大小写。不能凭存在性确认每张地图完整。
- 客户端根目录的 Game.exe：需要后续单独确认版本、授权及实际握手兼容性。

## SQL 恢复后的人工检查（仅隔离测试实例）

固定上游 database.py 的 restore、provision、compatibility、prepare-logs 会实际修改 SQL 实例。不要在生产库上使用，先核实授权及备份版本。恢复后运行本仓库 [只读 SQL 清单](../database/check-login-contract.sql)；仅检查存储过程存在与可见性，不执行登录，不导出账户数据。

上游 research/protocol.md 记录：活跃 MD5 路径期待 usp_try_gamelogin_korea，目前缺失；可用的旧版路径是 PS_UserData.dbo.usp_Try_GameLogin3_R。master.dbo.fn_md5 是独立兼容函数，不代表 MD5 登录存储过程已经补齐。不得通过固定成功响应、关闭认证或猜测 SQL 逻辑来解决。

验收须追加备份 RESTORE/DBCC CHECKDB 结果、真实 SQL 契约检查、资源加载测试和原版客户端测试。现阶段尚无本地授权资源，不能完成这些步骤。

地图别名与 MapCount 完整解析由 [C++ 地图检查工具](ep45-world-bootstrap.md) 验证；此 Python 工具只做布局检查。
