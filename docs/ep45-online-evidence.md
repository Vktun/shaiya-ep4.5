# P0 — 受控移动、普通攻击击杀与保存重登证据

当前 `launch_local.py` 仍只提供 login/roster；完整 WorldRoot 启动、授权参考链接、真实 SQL 与原版 Game.exe 都未完成联调。本工具不是游戏服务器、自动化玩家、反作弊绕过或网络验收程序。复用原版客户端指纹检查及 SELECT-only persistence v2。它仅验证操作者提供的证据是否一致，不认证证据来源、产生时间或攻击因果，不证明原版版本或可玩性。

## 受控用例

先取得许可并建立隔离真实服务端、可信客户端指纹及专用测试账号。原版客户端创建角色（另行验收），退出并等待真实保存 drain。选定已知同地图移动终点及不会升级的普通攻击击杀奖励；独立确认奖励、坐标及其它实际应变字段，不得事后从 SQL 反推 expected。保持同一 UID/CharID/ServerID。先执行 `verify_original_client.py --expected-manifest`，保留 JSON；用原有 persistence capture 采集 before，按 persistence v2 定义 expected.json，至少显式含 MapID、PosX、PosZ、Exp。计划要求同地图、有至少0.1坐标差、正经验变化且不升级。实际 HP/Dir 等变化应事前明确，未指定字段与集合严格保持不变。

```bash
python3 scripts/verify_online_evidence.py prepare --client-report .local/client-report.json --trusted-manifest .local/trusted-client.json --before .local/before.json --expected .local/expected.json --output .local/plan.json
```

计划绑定原始报告、before 和 expected 的字节 SHA256、可信指纹与角色身份；输出不覆盖。先保存计划再执行操作。原版客户端依次观察 login、select、enter_map、move、normal_attack_kill、logout_drain、relogin、final_logout_drain。首次退出 drain 后采集 after，重登无额外操作、再次退出 drain 后采集 relog。操作者记录 observations.json，schema 为 ep45-operator-observations-v1，identity 为实际 [UID,CharID,ServerID]，plan_sha256 是 plan.json 文件的 SHA256，stages 为以上八项按顺序的数组，每项 {"stage":"login","result":"observed","note":"实际观察记录"}；只有确实观察到才填 observed，勿填合成成功。可用 sha256sum 或 Get-FileHash 计算计划文件哈希。不要在 note 记录密码、令牌或敏感账号信息。报告及数据库证据留在 .local，不提交仓库。

```bash
python3 scripts/verify_online_evidence.py verify --plan .local/plan.json --client-report .local/client-report.json --trusted-manifest .local/trusted-client.json --before .local/before.json --expected .local/expected.json --after .local/after.json --relog .local/relog.json --observations .local/observations.json
```

返回0仅表示 supplied_evidence_consistent_only，1为持久化断言不符，2为证据缺失或格式不符。不能从哈希推断提交先后，也不能从经验变化证明真实攻击路径；记录的手工观察不是可信遥测。真实数据仍需人工与授权原版对照。不要用此工具替代角色创建、技能、AI、掉落、完整事务或异常断线验收。独立回归使用合成 JSON，只测试证据校验、错配拒绝、计划不覆盖；尚未真实执行游戏闭环。
