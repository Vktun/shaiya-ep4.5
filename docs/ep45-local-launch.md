# 隔离本地启动入口

仅支持既有 login（离线 realm）和 roster（角色选择）模式，不宣称完整 WorldRoot 已启动。使用授权的本机可丢弃 SQL Server、真实已绑定测试身份及原版资源。

1. 安装 pyodbc、FreeTDS ODBC driver 及构建依赖，执行独立构建。
2. 参照账号绑定说明创建 .local/accounts.sqlite，并将真实授权测试身份绑定到本地凭据。目录和文件须私有。
3. 复制 config/local-launch.example.json 到 .local/launch.json，按本机路径修改；相对路径相对于配置文件目录。仅允许模式、账号文件和模式所需参数，不包含密码。
4. 在受保护的环境中设置 ETERNITY_DB_USER、ETERNITY_DB_PASSWORD，以及必要的 ETERNITY_DB_DRIVER、SERVER、PORT；DATABASE 固定 PS_GameDefs。启动预检复用同一 FreeTDS ODBC 属性及连接参数，不使用另一套 EP45_AUDIT_* 身份。

```bash
python3 scripts/launch_local.py --isolated-test --config .local/launch.json
# 取得参考工程使用权并完成授权构建后：
python3 scripts/launch_local.py --isolated-test --config .local/launch.json --start --authorized-reference
```

默认只检查：配置、本地私有 SQLite、启用测试身份（最多1000）、SQL 元数据与每个身份精确匹配；roster 还检查资源布局。显式启动前执行 ep45-map-check，之后用 execve 替换为实际 probe 进程，SIGINT/SIGTERM 由原有 transport drain 处理。login_port 可选非零端口（login 模式 JSON 必填）；roster 保持 30800/30810 固定端口，database_id 1–255。示例仅提供 roster 配置，不自动建立原版数据。预检通过不是 SQL 过程执行、端口占用、事务、客户端或完整世界验证。不要使用生产库或公网。

当前未执行授权链接和真实 SQL/客户端启动；CI 使用模拟 SQL、临时 SQLite 和合成资源验证拒绝路径及命令生成。

## 可选 Parsec 跨资源预检

先按 tools/parsec-probe/README.md 构建固定 MIT ParsecProbe.dll。仅 roster 配置可增加 resource_audit：

```json
{
  "policy": "report",
  "probe": "../tools/parsec-probe/bin/Release/net10.0/ParsecProbe.dll",
  "items": "../original/client/extracted/Item.SData",
  "catalog": "catalog.json",
  "maps": [{"id": 0, "file": "0.svmap"}]
}
```

该对象嵌入原 roster JSON；路径相对配置目录。Map ID 由调用方明确指定，文件名必须覆盖 Map.ini 同目录下 Map/*.svmap 的全部文件，不猜测文件名为 ID。NpcQuest.SData 和地图直接使用启动器实际资源路径。Item.SData 及 mobIds/mapIds 目录由调用方提供合法明文及经核对的 ID，不从 Monster.SData 行号推断。默认未配置时原行为不变。report 允许诊断发现但报告数量；require 为明确选择的严格门禁。两种策略均拒绝工具失败、无效结果及缺失输入，在 SQL 连接和启动前执行。子进程不继承 ETERNITY_DB_* / EP45_AUDIT_* 环境变量。该检查不是原版行为证明，不保证地图与 SQL ID 目录来源一致、不证明战斗或碰撞可用，也不替代 ep45-map-check。工具超时300秒，地图数上限512，为诊断限制。

## 自动导出怪物及地图编号目录

在受保护的本机隔离 SQL 环境中执行（沿用启动器 ETERNITY_DB_* 设置）：

```bash
python3 scripts/export_world_catalog.py --isolated-test --map-ini original/server/Data/Map.ini > .local/catalog.json
```

请输出到新文件，勿覆盖原版资源。工具先检查 Map.ini 的 BASE/MapCount、SET_ZONE_n/MapName 与实际文件，未指定 MapName 时使用编号加 .svmap；允许不同 ID 共用同一文件。Map ID 来源为配置而非 SQL 或文件名。SQL 先检查 PS_GameDefs.dbo.Mobs.MobID 可见性，再执行固定只读 SELECT TOP，不调用未知过程、不修改数据库；缺少该表/列即失败，不猜测替代结构。参考依据为固定 Eternity 9388749 的 definitions.cpp 中 MobID 字段及 map_config.cpp 中地图编号规则（仅参考契约，不复制源码）；原工程 tests/test_map_check.py 已包含共享 svmap 用例。输出 mobIds/mapIds 可直接供 audit_world 使用，maps 可复制进 resource_audit.maps；仍须检查额外未配置地图及目录是否覆盖。严格 INI 子集和 512 地图、100000 怪物预算是本工具约束；不等同原版 Win32 INI 解析，实际 SQL 表可见性与原版数据未验证。原版 map-check 使用向上取整位图长度的 81 格 fixture，而 Parsec 目前只接受整字节位图尺寸；因此不能将 Parsec 预检作为原版地图完整性的唯一门槛。

## 授权 EP4.5 地图预检模式

resource_audit 可显式选择 `"map_source": "reference"`，此时删除原来的 maps 列表（地图映射由现有授权 ServerMaps 加载器从 Map.ini 读取）。policy、probe、items、catalog 保持不变。默认或 `"map_source": "parsec"` 仍需显式 maps，且只用于诊断其已支持的格式，不会自动回退到参考组件。参考模式必须在每次执行时提供 --authorized-reference，即使只预检不启动，也不会由配置自动推断授权。固定使用 build/login-compat/ep45-map-check，不接受配置指定任意执行文件。

```bash
python3 scripts/launch_local.py --isolated-test --config .local/launch.json --authorized-reference
```

先完成授权参考构建。参考模式通过 audit_world.py 的 --reference-map-check 和 --map-ini 参数获取实际配置地图引用，要求目录 ID 与加载结果一致。检查报告必须标记正确的 mapSource，不允许静默切换解析器；Map.ini 和 NpcQuest.SData 使用启动器实际资源路径。两种模式保留 report/require 策略，失败均阻断，预检在 SQL 连接之前完成。授权 C++ 构建、真实资源以及实际运行仍需单独验证；独立 CI 使用模拟命令验证授权、参数和拒绝路径。

## 可选完整世界资源加载预检

roster 配置可额外加入 `world_resources` 对象，包含六个明确从获授权环境取得的整数：`mob_max_id`、`mob_skill_max_id`、`item_server_id`、`item_start_id`、`item_object_serial`、`random_seed`。不使用行数推测原版 allocation maxima，不提供虚构默认值。必须存在非空原版 SequenceItemCreate.ini。每次运行必须显式提供 --authorized-reference；没有该参数在打开 SQL 前拒绝。既有文件/身份/SQL metadata 检查完成并关闭 Python SQL 连接后，使用同一隔离 ETERNITY_DB_* 环境调用固定 `build/login-compat/ep45-world-resource-check`，按其参数顺序加载真正 WorldResources（原始 definitions、地图、怪物技能、物品掉落、序列和角色创建规则）。300 秒超时、失败均阻断；不记录子进程可能带敏感 SQL 信息的输出。未配置时既有 login/roster 行为不变。该检查不调用 prepare_world_host、不启动 WorldRoot、不验证 gameplay；--start 仍为既有 login/roster probe，不自动升级成完整游戏服务。授权构建、原版 SQL 和实际资源尚未运行。新增独立 Python fixture 覆盖参数域、授权、固定路径、SQL 环境、失败拒绝及身份检查顺序。
