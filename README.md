# Shaiya EP4.5

目标：恢复经典 EP4.5（60 级）原版游戏的完整可运行环境，优先保证客户端登录、角色创建、进入地图、移动、战斗与持久化。现阶段不增加游戏内容、不调整数值、不引入 EP5/EP6 玩法，也不进行 UI 或引擎重制。

## 当前阶段：EP45-004 / EP45-006 集成验证（尚不可完整游戏）

使用 [Eternity](https://github.com/Spelunkern/Eternity) 固定提交作为只读参考基线，未完成独立源码还原或游戏运行验收。上游未声明开源许可证，使用或派生源码前须核实授权。

```bash
git clone https://github.com/Vktun/shaiya-ep4.5.git
cd shaiya-ep4.5
bash scripts/verify-ep45.sh independent
```

默认入口不检出或构建参考工程。取得参考使用许可后，初始化固定子模块，再运行 `bash scripts/verify-ep45.sh --authorized-reference`；详见 [集成验证](docs/ep45-verify.md)。

构建依赖、日志及限制见 [构建基线](docs/ep45-baseline.md)。自动化运行记录见 [Actions](https://github.com/Vktun/shaiya-ep4.5/actions)。

## 客户端

优先执行 [原版客户端验收入口](docs/ep45-original-client-check.md)，使用合法版本匹配的原版客户端完成在线闭环。自主客户端仅用于兼容及诊断。

自主 C++20 客户端登录通信核心已开始开发；当前仅本机联调程序，尚非完整 Game.exe。见 [客户端构建及兼容说明](docs/ep45-client.md)。

## 工程导航

- [资源及数据库预检](docs/ep45-resource-preflight.md)
- [分阶段 SQL 契约检查](docs/ep45-sql-contract.md)
- [新账号认证](docs/ep45-auth.md)
- [测试账号身份绑定](docs/ep45-account-bootstrap.md)
- [登录兼容与 SQL 身份校验](docs/ep45-login-compat.md)
- [隔离角色选择入口](docs/ep45-roster.md)
- [真实 SQL 角色创建验收](docs/ep45-creation-check.md)
- [统一隔离启动入口](docs/ep45-local-launch.md)
- [地图环境预初始化](docs/ep45-world-bootstrap.md)
- [完整角色加载检查](docs/ep45-character-load.md)
- [在线服务生命周期](docs/ep45-runtime-lifecycle.md)
- [真实世界组装绑定](docs/ep45-live-world-binding.md)
- [地图对象池与服务绑定](docs/ep45-zone-objects.md)
- [怪物池及持续技能运行时](docs/ep45-mob-runtime.md)
- [Actor 场景与原版广播](docs/ep45-actor-scene.md)
- [原版入图与实体快照绑定](docs/ep45-zone-entry.md)
- [主地图与副本选择](docs/ep45-zone-selector.md)
- [原版世界帧及数据库调度](docs/ep45-world-schedule.md)
- [玩家移动及断线资源绑定](docs/ep45-movement.md)
- [角色保存及恢复文件](docs/ep45-save-binding.md)
- [开发路线图](ROADMAP.md)
- [开发约束](AGENTS.md)
- [参考项目索引](references/README.md)
- [正式源码目录说明](src/README.md)

参考源码与主工程分离，使用固定版本 Git submodule，不代表已经集成、编译或验证兼容。原版客户端、服务端二进制、数据库备份及美术资源应自行合法取得，不提交未经授权的文件或凭据。其他版本参考仅在需要时检出。

- [角色保存与重登一致性验收](docs/ep45-persistence-verification.md)

- [受控移动、战斗与重登证据校验](docs/ep45-online-evidence.md)
