# EP45-003 — 测试账号身份绑定

先通过已有合法、隔离的 SQL Server 管理流程取得测试身份。原版 Users_Master 写入规则、UID 分配及封禁字段尚未验证，本工具不插入 SQL 账户、不修改密码或原版表。采用已有 ep45-account 生成本地 PBKDF2 凭据，不重复实现哈希。

```bash
bash scripts/verify-ep45.sh independent
mkdir -p .local
chmod 700 .local
build/independent/src/server/auth/ep45-account .local/accounts.sqlite init
# EP45_AUDIT_* 指向本机隔离 SQL Server，只读账号须能查询 Users_Master 的 UID 和名称。
python3 scripts/bind_test_account.py --isolated-test --accounts .local/accounts.sqlite plan --manifest .local/test-identities.json
python3 scripts/bind_test_account.py --isolated-test --accounts .local/accounts.sqlite bind --username TestUser --uid 42 --account-cli build/independent/src/server/auth/ep45-account
```

manifest 示例：[{"username":"TestUser","uid":42}]（UID 仅示例，替换为实际授权测试身份）。支持最多 100 个身份的只读预检，禁止放密码。绑定逐个执行，交互输入两次密码。SQL SELECT 根据 UID 或用户名查询，要求唯一行及精确大小写匹配，拒绝歧义、SQL collation 冲突及本地重复账号。密码不经过命令参数、文件或日志，只通过 CLI stdin。文件要求私有 0600，父目录要求服务账号所有且无组/其他用户权限。工具仅适用于可信目录和停止其他管理员写入的测试环境，不防同 UID 的恶意替换。SQL/SQLite 之间无分布式事务；登录时仍由 IdentityGate 再次验证。若 CLI 超时或失败，检查本地状态再操作。

独立 CI 使用 SQL 游标 fixture、临时 SQLite 与 mock CLI 调用检查；此前实际 CLI 冒烟测试已通过。本轮真实 SQL 未运行。禁止将此方案用于公开服务或绕过原版账号状态/封禁；自动创建原版 SQL 身份仍需实际 schema 及原版创建过程契约。
