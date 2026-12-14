# 隔离本地启动入口

仅支持既有 login（离线 realm）和 roster（角色选择）模式，不宣称完整 WorldRoot 已启动。使用授权的本机可丢弃 SQL Server、真实已绑定测试身份及原版资源。

1. 安装 pyodbc、FreeTDS ODBC driver 及构建依赖，执行独立构建。
2. 参照账号绑定说明创建 .local/accounts.sqlite，并将真实授权测试身份绑定到本地凭据。目录和文件须私有。
3. 复制 config/local-launch.example.json 到 .local/launch.json，按本机路径修改；相对路径相对于配置文件目录。仅允许模式、账号文件和模式所需参数，不包含密码。
4. 在受保护的环境中设置 ETERNITY_DB_USER、ETERNITY_DB_PASSWORD，以及必要的 ETERNITY_DB_DRIVER、SERVER、PORT；DATABASE 固定 PS_GameDefs。启动预检复用同一 FreeTDS ODBC 属性及连接参数，不使用另一套 EP45_AUDIT_* 身份。

```bash
python3 scripts/launch_local.py --isolated-test --config .local/launch.json
# 取得参考工程使用权并完成授权构建后：
python3 scripts/launch_local.py --isolated-test --config .local/launch.json --start --authorized-reference
```

默认只检查：配置、本地私有 SQLite、启用测试身份（最多1000）、SQL 元数据与每个身份精确匹配；roster 还检查资源布局。显式启动前执行 ep45-map-check，之后用 execve 替换为实际 probe 进程，SIGINT/SIGTERM 由原有 transport drain 处理。login_port 可选非零端口（login 模式 JSON 必填）；roster 保持 30800/30810 固定端口，database_id 1–255。示例仅提供 roster 配置，不自动建立原版数据。预检通过不是 SQL 过程执行、端口占用、事务、客户端或完整世界验证。不要使用生产库或公网。

当前未执行授权链接和真实 SQL/客户端启动；CI 使用模拟 SQL、临时 SQLite 和合成资源验证拒绝路径及命令生成。
