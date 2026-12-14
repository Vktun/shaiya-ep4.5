# EP45-003 — 登录兼容与身份校验

本次新增 IdentityGate：新密码验证成功后才以正数 UserUID 查询原版 PS_UserData.dbo.Users_Master，要求唯一行且 UserUID、UserID 精确匹配。SQL 异常、缺失行、账号不一致、无效会话均拒绝。无原版 MD5 存储过程依赖。不执行 INSERT/UPDATE，不自动创建 SQL 用户，不猜测账号状态字段。

## 默认测试（不依赖原版资源）
```bash
cmake -S src/server/auth -B build/auth -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/auth --parallel 2
ctest --test-dir build/auth --output-on-failure --no-tests=error
```

身份测试使用独立临时 SQLite 与模拟 SQL 身份回调；不等于真实 SQL/TCP 通过。

## 可选原版协议接入（仅隔离环境）
先确认 Eternity 和原版资源使用许可、准备匹配原版 SQL 测试库。此入口只链接参考工程公开接口，不复制上游源码。需要原有依赖及 libsqlite3-dev。默认不参与 CI 构建。

```bash
git submodule update --init -- references/core/Eternity
cmake -S src/server/login_compat -B build/login-compat -G Ninja -DEP45_AUTHORIZED_REFERENCE=ON
cmake --build build/login-compat --target ep45-login-probe --parallel 2
# 在受保护的本地环境中配置 ETERNITY_DB_SERVER/PORT/USER/PASSWORD/DATABASE/DRIVER
# SQL 账号仅授予所需的只读访问；不得使用生产库。
build/login-compat/ep45-login-probe --isolated-test .local/accounts.sqlite
```

使用已有 ep45-account CLI 将测试账号绑定至经人工确认的 UserUID。探针每次成功认证都检查真实 SQL 身份；若绑定错误，不会创建会话。原版客户端仅能连接本机 127.0.0.1，realm 固定 offline；不提供世界入口，不创建角色。实际客户端握手、SQL、参考工程链接编译尚待测试。

## 后续账号创建

运行 database/inspect-account-schema.sql 获取字段、默认值、索引、约束和触发器元数据。核对原版 UserUID 分配、账号状态、角色创建依赖之后才能实现事务式创建，不能凭空补造 Users_Master 记录。新账号启停以本地认证库为准；尚未整合原版 SQL 状态、封禁、在线会话吊销、密码重置。仅隔离测试，禁止公开部署。

认证回调现已接入[单进程登录限流](ep45-auth-limits.md)，新增模块测试待 CI；尚非生产安全方案。

## 角色选择模式

新增 [--isolated-roster](ep45-roster.md) 模式可在授权及真实隔离 SQL 环境下组装共享会话及角色选择服务；默认离线探针保持不变。限流独立 CI 已通过，角色选择入口尚待链接与真实客户端验证。
