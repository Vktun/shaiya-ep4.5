# WORLD-008C / WORLD-009 — 真实世界组装绑定

新增 live_world_binding，直接面向固定参考提交已有的 WorldRoot<VerticalWorldSession>、VerticalWorldSessionSqlOwner 及 WorldServer，不重新实现玩法。当前是可供调用的 C++ 组装库，尚未在现有 isolated-roster 启动入口实例化。

## 绑定职责

- compose_root 复用同一个 session owner 的 registry、admission 和更新回调，校验实际 MobPool 与 zone service 使用的是同一实例。
- bind_live_transport 仅在真实 root 已启动、admission 未关闭、网络 registry 和 realm 一致时构造监听器。使用 owner.sql_factory 连接角色列表、角色命令、SQL 异步角色选择和持久化缓存；不允许替代的假身份或固定成功回复。
- WorldServer 的 owner_identity 来自同一实际 registry；retained_world_lookup 通过 world strand 查询真实保留会话，关闭中仍保留的角色也不允许被新连接抢占。没有可用 owner 时返回未知，而不是假定不存在。
- 角色 SQL loader 使用显式共享库存、技能、任务及点数池。当前只允许本机测试网络及 SQL，不自动公布 realm、不启动监听器、不创建假角色。

## 正式运行需要的服务

调用者须先组装真实 WorldUsers、VerticalWorldSessionSqlOwner::Runtime::Ports、VerticalWorldSessionAdmissionPorts、SQL preparation/save、MobZoneServicesInputs、AI、NPC、尸体、物品、场景发送、guild、disconnect 与真实 world frame update。然后 compose_root，在同一 world strand 绑定各 phase、调用 root.start()，再 bind_live_transport。socket IO 与 world IO 必须能独立运行，防止 serialized application 等待同一线程。启动失败不得公布可进入的 realm。

关闭须先停止新连接和 session owner 的接入、关闭实际 transport、等待真实 session/DB/地图租约 drain，再执行 root 的 shutdown。注意 root 持有 owner 的资源别名，不能在释放 root 前调用最终 owner.shutdown()；应先确认所有 session 已释放、停止世界与释放地图，再释放 transport/root 及其别名，最后执行 owner.shutdown()。本库不冒充完整 shutdown coordinator。

## 验证

在确认参考使用许可后，手动运行 EP4.5 authorized reference link 工作流。它额外构建 ep45-live-world 静态库，验证当前固定版本的接口能否编译；不会运行真实 SQL 或公开世界。现有独立 Runtime CI 已通过，但不覆盖此库。

真实 actor/zone 服务仍未完整绑定；本次不宣称 WorldRoot 已实际启动或角色已进入地图。真实 SQL、资源及客户端验收仍是发布阻塞项。

新增 [真实生命周期绑定](ep45-live-world-lifecycle.md)，复用 Root.start/真实 transport stop/DB drain/owner shutdown；仍需要实际完整运行时 provider 与执行器所有者。
