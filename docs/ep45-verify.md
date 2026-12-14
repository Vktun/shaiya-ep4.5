# 集成验证入口

Ubuntu 24.04 / WSL2；先安装 cmake ninja-build g++ libssl-dev libsqlite3-dev python3。

```bash
bash scripts/verify-ep45.sh independent
```

根 CMake 仅构建本项目独立账号认证、Runtime 及恢复文件模块；一次 CTest 运行包含 8 个 C++ 测试目标及 2 个 Python unittest 集合。不下载参考源码，不连接 SQL 或启动游戏。独立 CI 对所有 server、脚本、测试更改触发。

授权链接使用同一执行入口（另需 unixodbc-dev libasio-dev）：

```bash
# 仅在有权构建及使用固定参考时执行
git submodule update --init -- references/core/Eternity
bash scripts/verify-ep45.sh --authorized-reference
```

独立及授权构建使用不同 build 目录，避免 BUILD_TESTING 的缓存设置互相影响。授权 workflow_dispatch 必须明确勾选授权；未勾选返回失败，不以跳过的 job 冒充成功。执行实际链接及已有 fixture/参数检查，但即使通过也不等于在线世界可用。没有将此工作流代为授权或执行。

持久化审计快照升级为 v2：遗漏的核心字段及集合默认不允许变化；确需变化的集合提供独立预期 count/sha256（groups）；旧 unchanged_groups 可保留但不得与 groups 冲突。空集合摘要含列结构。v1 快照需重新采集。仍需实际 SQL 与客户端验证，不新增玩法。
