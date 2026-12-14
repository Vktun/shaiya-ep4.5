# EP45-004 / WORLD-008 — 地图环境预初始化

固定参考提交 9388749c5ceade45b2bf53ed12ec21dd8ad56579 已包含 WorldRoot、VerticalWorld、WorldFrameDriver、WorldShutdownCoordinator、VerticalWorldSessionOwner 与 WorldAdmission。正式运行应复用这些所有者与调度器，而不是再造一套世界对象。

## 本次交付

- map_bootstrap：检查 Map.ini 的真实配置、别名、文件存在和路径边界；使用参考 ServerMaps/ZoneEnvironment 解析地图并构建门、区域及天气模板。
- ep45-map-check：离线地图解析入口，不使用 SQL，不启动监听器，不生成怪物或 NPC 实例。
- isolated-roster 启动复用地图路径校验，并在加载实际 WorldAssets 后检查全部环境模板，再创建角色服务。
- 资源布局预检补充 GuildHouse.ini（WorldAssets 的实际必需文件），支持别名 .svmap 文件；完整 MapCount 检查交给 C++ 地图入口。
- 授权参考链接工作流新增合成地图测试（不依赖原版资产）。仅确认使用授权后手动运行。

## 构建和检查

```bash
git submodule update --init -- references/core/Eternity
cmake -S src/server/login_compat -B build/login-compat -G Ninja -DEP45_AUTHORIZED_REFERENCE=ON
cmake --build build/login-compat --target ep45-map-check --parallel 2
python3 tests/test_map_check.py build/login-compat/ep45-map-check -v
build/login-compat/ep45-map-check /path/to/Data/Map.ini
```

输出统计的是配置地图、主地图候选、实例定义及环境模板，不是已启动的地图。路径校验仅面向受信任、静态的本地资源目录；不可用于处理不受信任的并发文件变更。尚未实际链接或验证原版地图。

## 后续真实世界组装顺序

| 阶段 | 参考接口 | 未满足的生产依赖 |
|---|---|---|
| 地图资产 | WorldAssets / ServerMaps / ZoneEnvironment | 真实 EP4.5 文件及 SQL 定义验证 |
| 主地图和动态实例 | VerticalWorld / MobZoneServices / MobPrimaryZones | 同一 MobPool、NPC、尸体、物品、AI 及 linked/obelisk 服务 |
| 世界根 | WorldRoot::create_with_session_owner | 同一 world strand、同一网络 registry、真实 update/overrun/failure |
| 角色选入 | VerticalWorldSessionOwner / VerticalAsyncSelection | SQL Players、持久化绑定、真实 actor 及场景 |
| 入图 | WorldAdmission / ZoneEntry / EntryDelivery | zone lease、注册、场景传输、进入状态切换 |
| 正常退出 | WorldShutdownCoordinator / WorldFrameDriver | 停止接入及生产者、真实 DB drain、会话和地图租约释放 |

WorldRoot 与 VerticalWorldSessionOwner 必须共享同一所有者和串行执行上下文；不得单独创建第二套 admission 或 registry。SerializedWorldApplication 需要仍在运行的 world executor，不能在同一阻塞线程等待它。所有未绑定服务仍是阻塞项，不允许用空实现或固定成功伪造入图。

当前尚未初始化任何 live RuntimeZone，未完成角色入图。原版玩法与数值不改动。
