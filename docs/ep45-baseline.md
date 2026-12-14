# EP45-001 构建基线

固定参考版本：`9388749c5ceade45b2bf53ed12ec21dd8ad56579`，来自 [Eternity](https://github.com/Spelunkern/Eternity)。上游 README 明确标注尚不可完整游戏。

## 本地构建（Ubuntu 24.04 / WSL2）

先核实对参考项目及其资源的合法使用权限。只初始化核心参考，不下载其他 Episode。

```bash
git submodule update --init -- references/core/Eternity
sudo apt-get update
sudo apt-get install -y cmake ninja-build g++ unixodbc-dev libssl-dev libasio-dev
bash scripts/build-ep45.sh
```

产物：`build/ep45-baseline/eternity-server`，日志：`build/ep45-baseline/logs/baseline.log`。可通过 EP45_BUILD_JOBS 设置并行数。脚本检查固定 SHA、跟踪文件干净、原版文件校验、CMake 构建和 CTest，并且不启动对外网络服务。

CI 使用 Ubuntu 24.04 与上游一致的依赖、Debug 编译和两个并行任务。不会恢复私有数据库，不会发布原版资源或二进制。CI 成功仅说明无需私有资源的测试通过；不能证明可登录游戏或完成原版行为。

## 后续阻塞项

1. 上游 MD5 登录路径依赖缺失的原版 SQL 存储过程，须从合法、版本匹配的原版数据库核对；不得绕过身份验证。
2. 上游已有角色进入与世界管理组件，但尚未全部接入在线服务。优先分析依赖组装、角色载入、地图生命周期、实体同步及保存。
3. EP4.5 客户端源码及资源授权未确认。暂用具有合法使用权的匹配原版客户端进行行为验证。
4. Eternity GitHub 元数据未声明许可证，固定提交未发现根目录 LICENSE。先核实许可，再决定正式服务端源码是否从该项目派生。
