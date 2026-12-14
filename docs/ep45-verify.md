# 集成验证入口

Ubuntu 24.04 / WSL2；先安装 cmake ninja-build g++ libssl-dev libsqlite3-dev python3。

```bash
bash scripts/verify-ep45.sh independent
```

根 CMake 仅构建本项目独立账号认证、Runtime 及恢复文件模块；一次 CTest 运行包含 8 个 C++ 测试目标、5 个 Python unittest 集合及 1 个实际账号 CLI 冒烟测试。不下载参考源码，不连接 SQL 或启动游戏。独立 CI 对所有 server、脚本、测试更改触发。

授权链接使用同一执行入口（另需 unixodbc-dev libasio-dev）：

```bash
# 仅在有权构建及使用固定参考时执行
git submodule update --init -- references/core/Eternity
bash scripts/verify-ep45.sh --authorized-reference
```

独立及授权构建使用不同 build 目录，避免 BUILD_TESTING 的缓存设置互相影响。授权 workflow_dispatch 必须明确勾选授权；未勾选返回失败，不以跳过的 job 冒充成功。执行实际链接及已有 fixture/参数检查，但即使通过也不等于在线世界可用。没有将此工作流代为授权或执行。

持久化审计快照升级为 v2：遗漏的核心字段及集合默认不允许变化；确需变化的集合提供独立预期 count/sha256（groups）；旧 unchanged_groups 可保留但不得与 groups 冲突。空集合摘要含列结构。v1 快照需重新采集。仍需实际 SQL 与客户端验证，不新增玩法。

## 统一 CI 首次失败的修复

运行 49212812785 的 25 个构建步骤成功，10 个 CTest 项目中 9 个通过；资源预检 Python 测试由于从 build 目录执行，不能导入 scripts 模块。根 CMake 现为 Python unittest 显式设置源码根目录为工作目录，不依赖调用者当前路径。新 CLI 冒烟测试执行真实 ep45-account，验证独立 SQLite 初始化、私有权限、创建、重复身份拒绝、正确/错误密码、禁用及恢复，并确认未初始化数据库不会因验证而被创建。只使用临时合成账号，无 SQL Server、客户端或原版资源。

上一轮统一独立 CI 已通过（49213127787）。新增 SQL 元数据契约测试，不连接真实数据库。

SQL 契约 CI 已通过（49213559177）。新增身份预检和绑定测试。

新增本地启动配置与预检测试，上一轮身份绑定 CI 通过（49214364879）。
