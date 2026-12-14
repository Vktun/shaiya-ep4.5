# WORLD-001/002 — 隔离角色选择入口

新增 --isolated-roster 模式，在同一进程中组合 LoginServer、SessionRegistry、WorldServer 和 CharacterCommands。认证使用独立账号库、身份门控和限流；不调用缺失的 MD5 存储过程。

## 使用边界

必须先确认上游及原版资源许可。仅用本地、专用、可丢弃的 SQL Server 测试库，禁止生产数据库。登录和世界监听均限制为 127.0.0.1；SQL 连接也限制为 localhost/127.0.0.1（这不能证明数据库本身是隔离实例）。本模式会通过原版过程写入测试角色、装备、阵营、删除状态和世界日历，需备份并明确使用测试账号。原版 SQL 状态/封禁及角色权限仍待核实。

## 构建

```bash
git submodule update --init -- references/core/Eternity
cmake -S src/server/login_compat -B build/login-compat -G Ninja -DEP45_AUTHORIZED_REFERENCE=ON
cmake --build build/login-compat --target ep45-login-probe --parallel 2
```

授权确认后可手动运行 GitHub Actions 的 EP4.5 authorized reference link 工作流，勾选授权输入；仅编译链接及拒绝无效参数，不发布游戏二进制和资源。

## 运行

配置既有 ETERNITY_DB_* 环境变量；初始化本地认证库并绑定已核实的 SQL 游戏身份。准备真实、版本匹配的 Map.ini 及其相邻资源。

```bash
build/login-compat/ep45-login-probe --isolated-roster .local/accounts.sqlite /path/to/Data/Map.ini 1
```

默认 DB ServerID 为 1，允许显式 1–255；它与网络 realm 0 不等价。登录固定 30800，世界固定 30810；realm 广告 127.0.0.1。旧 --isolated-test 模式保持离线 realm，可指定登录端口。

加载游戏定义、地图和创建规则成功且两个监听器完成构造之后，才公开 realm。复用上游的 roster/load 与角色命令入口，不编造游戏地图进入响应。角色进入世界仍未实现。

## 验收顺序（待真实环境）

1. 无效密码/不存在的 SQL 身份被拒绝。
2. 合法测试账号能看到在线 realm。
3. 选择 realm 后，WorldServer 使用共享 registry 校验一次性 token。
4. 获取原版五槽角色列表；选择阵营、创建角色；退出重登数据一致。
5. 验证重复登录、错误或过期 token 与关闭行为。
6. 角色进入地图不得标记已完成；下一阶段才接入真实 world owner。

本次只提交了入口组装及独立参数测试，尚未链接参考代码或实测 SQL/客户端。真实账号自动创建仍依赖实际表结构；不伪造原版 SQL。
