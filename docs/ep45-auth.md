# EP45-003 — 新账号认证兼容

不再把缺失的原版 MD5 存储过程作为自有登录服务的硬依赖。此为独立实现，不复制上游程序源码，不伪造缺失 SQL 过程，不修改原版游戏内容。

## 已实现

- C++20 认证核心 + 本地账号管理 CLI，SQLite 仅存认证数据，不替代原版 SQL Server 游戏库。
- PBKDF2-HMAC-SHA256 600000 次迭代、16 字节随机盐、32 字节验证值、常量时间比较；不保存明文或 MD5。
- 当前参考客户端解析 username/password 各最多 12 字节；本实现限制可打印 ASCII，创建密码 8–12 字节，大小写敏感。
- 正常登录返回 Status=0、既有正数 UserUID；不存在、错误或禁用统一返回 Status=-3、UserUID=0。不分配游戏 UserUID，不开放自注册，不给予管理员权限。
- 账号创建需要操作员先在合法隔离的游戏 SQL 库确认并分配真实 UserUID；CLI 的绑定本身不验证 SQL，禁止猜测或绑定他人账号。

## 构建及本地测试

```bash
sudo apt-get install -y cmake ninja-build g++ libssl-dev libsqlite3-dev
cmake -S src/server/auth -B build/auth -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/auth --parallel 2
ctest --test-dir build/auth --output-on-failure --no-tests=error
mkdir -p .local
chmod 700 .local
build/auth/ep45-account .local/accounts.sqlite init
# UID_FROM_SQL 替换为已确认属于该测试账号的真实正整数 UserUID
build/auth/ep45-account .local/accounts.sqlite create testuser UID_FROM_SQL
build/auth/ep45-account .local/accounts.sqlite verify testuser
```

密码由 stdin 输入，TTY 不回显；不要使用命令行参数或日志传递密码。账号数据库须保留本地并限制文件权限。

## 尚未接入

参考上游的 LoginServer Authenticate 回调可承接本模块返回值；实际接入需确认上游授权，保留会话、重复登录、realm 和 world token 逻辑，并验证原版客户端凭据确实可由既有协议解析。上线前必须实现每账号/IP 限流、并发 KDF 限制、审计、密码重置、真实 SQL 身份绑定检查，以及验证停用与在线会话策略。旧客户端传输协议不能视为现代安全协议，当前仅用于隔离测试。未验证真实客户端、数据库、角色创建，不能声明游戏可登录。

原版 MD5 路径缺失仍是原版行为还原的研究项，不是本独立认证实现的前置条件。

建议使用 [测试身份预检与绑定入口](ep45-account-bootstrap.md)，它会在本地凭据创建前查询真实 SQL 游戏身份。原版 SQL 用户初始化仍需确认实际契约。
