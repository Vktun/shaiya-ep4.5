# Shaiya EP4.5

目标：恢复经典 EP4.5（60 级）原版游戏的完整可运行环境，优先保证客户端登录、角色创建、进入地图、移动、战斗与持久化。现阶段不增加游戏内容、不调整数值、不引入 EP5/EP6 玩法，也不进行 UI 或引擎重制。

## 参考工程

参见 [references/README.md](references/README.md)。参考源码与主工程分离，使用固定版本的 Git submodule，不代表已经集成、编译或验证兼容。

```bash
git clone https://github.com/Vktun/shaiya-ep4.5.git
cd shaiya-ep4.5
git submodule update --init
```

请先核实各上游项目的许可及内容，再下载或使用相应参考工程。原版游戏客户端、服务端二进制、数据库备份和美术资源应自行合法取得，不提交未经授权的文件或凭据。

## 当前阶段

EP45-001：固定服务端参考版本并验证构建。尚未完成本项目实际编译、数据库恢复或原版客户端进入游戏的验收。
