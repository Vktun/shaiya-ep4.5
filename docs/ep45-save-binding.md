# WORLD-013 — 角色保存准备与恢复文件

make_save_preparation 使用固定参考的 vertical_world_session_sql_account_preparation_provider，保留实际 DB job dispatcher，使用同一 social account mutex、每角色 SQL 连接及真实 ACK router。调用者仍需提供实际 UserLifecycleState、save_friends/save_blocks、leave/reset/roster、其它数据库回复和 failure 服务，并在构建 SessionOwner 时传入 RuntimePreparationProvider。数据库必须为本机专用测试实例。

live_save_position 供 VerticalSaveCoreSkillServices::position 使用：从实际 ZoneUsers 取得当前坐标，验证 actor、会话及地图一致性。不使用登录快照，不修补错误坐标。调用者在世界 strand、地图成员关系仍有效时调用；绑定实际技能、效果、任务、快捷栏与 zone disconnect 后，既有参考保存流程负责序列化与 SQL 存储过程。

## 恢复文件与验证限制

先在可信且不可被其它用户替换的父目录下建立服务账号独占的 0700 目录（例如 mkdir -m 700 /absolute/private/recovery）。每次准备分配一个独立 0600 空文件，防止覆盖其它会话；上游稍后按原版格式追加恢复 SQL。目录及所有父目录必须受信任，本实现不是针对恶意同 UID 或父目录替换的隔离沙箱。原版恢复格式可能包含未转义 SQL 字符串、旧版过程参数及个人游戏数据，严禁自动执行，必须人工核对。空文件也保留，需人工按保留策略处理，不自动删除。

重要：上游 execute_character_save 忽略 begin/commit/rollback 返回值，CharacterSaveStore 也未公开恢复文件 persisted 结果。0302 退出确认与 legacy_success 都不能证明提交成功。本次只增加诊断事件计数，不能可靠判断所有 SQL 或文件写入失败；不修改原版行为、不宣称持久化成功。真正验收须通过授权链接、实际 SQL 事务异常测试及退出后重新读取数据比较。此限制是发布阻塞。

独立 Runtime CI 新增恢复文件权限、唯一路径、拒绝公开目录/符号链接测试，不需原版资源。save_binding 加入授权 reference-link 静态库，尚未实际链接，也未运行真实保存或重登。
